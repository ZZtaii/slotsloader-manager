// stagetest: runs the stage loader pass on a folder laid out like the game's
// (reframework\stage_mods, reframework\data\SF6_StageSlots_Data\loader\stage_paths.txt, reframework\title_mods,
// reframework\ui_mods), without the game. Usage: stagetest <fake game dir>   (prints the variants, the title screen's
//                               backgrounds (whose copy serves each movie) and the UI packs' tree)
//        stagetest --selftest   unit tests of the tile / variation guess, stage_slots.ini, the menu picture conversion,
//                               the title packs' choice (title_slots.hpp), the UI packs' tree (ui_slots.hpp) and the
//                               loaders' cache folders (common/cache_dirs.hpp, on a scratch folder under %TEMP%)
//        stagetest --check-title-banks <game dir> <bank file>...   (read-only) the game's title event banks against these banks
//        stagetest --music <game dir> <work dir> [<music mod>...]   the added music built on a scratch game folder and checked
//        stagetest --music-dir <game dir> <scratch game dir>       one build of that folder's music_mods (registry, cache kept), listed
//        stagetest --music-base <game dir> <out.pak>   a stand-in re_chunk_000.pak for a scratch game folder: the game files the
//                               added music reads (the whole loader then builds the stage mods' music options there)
//        stagetest --music-check <game dir> <scratch game dir> <stage pak>   that folder's built music checked (stage mods' songs too)
//        stagetest --convert-title-banks <game dir> <out dir> [--pcm] <bank file>...   refused banks converted (title_audio)
//        stagetest --make-base <out.pak> <natives path>...   a stand-in for the game's re_chunk_000.pak (each path holds
//                               a few bytes of its own), for the copies of the game's own files
#include <windows.h>
#include <stdio.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>
#include "pak.hpp"
#include "cache_dirs.hpp"
#include "mod_name.hpp"
#include "../loader/preview_tex.hpp"
#include "../loader/stage_classify.hpp"
#include "../loader/stage_loader.hpp"
#include "../loader/stage_log.hpp"
#include "../loader/title_slots.hpp"
#include "../loader/music_slots.hpp"
#include "../loader/music_bank.hpp"
#include "../loader/music_rsz.hpp"
#include "music_title.hpp"
#include "../loader/music_numbers.hpp"
#include "archive.hpp"
#include "patch.hpp"
#include "structural_msg.hpp"
#include <map>
#include <set>
#include "../loader/title_audio.hpp"
#include "../loader/sound_mods.hpp"
#include "../loader/vfx_mods.hpp"
#include "../loader/vfx_words.hpp"
#include <fstream>
#include <iterator>
#include "../loader/ui_slots.hpp"
#include "../loader/pic_cache.hpp"

namespace {

int g_fails = 0;
void check(bool ok, const char* what) {
    printf("  %-84s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++g_fails;
}

std::string P(const char* rel) { return std::string("natives/stm/product/") + rel; }

// The file lists of real mods (PC3, 2026-11-05), shortened to what decides.
void test_classify() {
    printf("tile / variation guess\n");
    // NULSPACE (pak): scenes only, its root prop scene among them
    StageKind k = classify_stage_variant("ess0000_00", {
        P("camera/scene/ess/ess0000_00_camera.scn.20"), P("environment/stage/scene/ess/ess0000_00/ess0000_00_env.scn.20"),
        P("level/scene/ess/ess0000_00/ess0000_00_level.scn.20"), P("light/scene/ess/ess0000_00/ess0000_00_light.scn.20") }, 0);
    check(k.tile && k.reason.find("root prop scene") != std::string::npos, "NULSPACE: tile (root prop scene)");
    // a voice slot's name as the player knows it (common/mod_name.hpp, the Manager's rules)
    check(mod_display_name("M.Bison Norio Wakamoto Final-1844-3-0-1723032601") == "M.Bison Norio Wakamoto Final", "mod name: Nexus tail cut");
    check(mod_display_name("Bison Voice.rar") == "Bison Voice", "mod name: archive extension cut");
    check(mod_display_name("Ryu-2") == "Ryu-2", "mod name: one short number kept");
    // Suzaku Castle over the Training Room: arena mesh and 188 new textures
    k = classify_stage_variant("ess0000_00", { P("environment/stage/resource/ess/ess0000_00/ess0000_00.mdf2.31"),
        P("environment/stage/resource/ess/ess0000_00/ess0000_00.mesh.230110883"), P("light/scene/ess/ess0000_00/ess0000_00_light_00.scn.20") }, 188);
    check(k.tile && k.reason.find("arena mesh") != std::string::npos && k.reason.find("188 files") != std::string::npos,
          "Suzaku Castle: tile (arena mesh, 188 new files)");
    // Training Void: the _00 mesh and collision
    k = classify_stage_variant("ess0000_00", { P("environment/stage/resource/ess/ess0000_00/ess0000_00_00.mesh.230110883"),
        P("environment/stage/resource/ess/ess0000_00/ess0000_00e.mcol.20021") }, 2);
    check(k.tile && k.reason.find("collision") != std::string::npos, "Training Void: tile (arena mesh, collision)");
    // Stage Lighting Overhaul, Training Room Red: camera, light, material, albedo
    k = classify_stage_variant("ess0000_00", { P("camera/scene/ess/ess0000_00_camera.scn.20"),
        P("environment/stage/resource/ess/ess0000_00/ess0000_00.mdf2.31"), P("environment/stage/resource/ess/ess0000_00/ess0000_00_albd.tex.241101895"),
        P("light/scene/ess/ess0000_00/ess0000_00_light_00.scn.20") }, 0);
    check(!k.tile, "Training Room Red (lighting): variation");
    // Stage Lighting Overhaul, Suval'hal Arena: a level scene and env_props_dynamic are not a new stage
    k = classify_stage_variant("ess0101_00", { P("environment/stage/scene/ess/ess0101_00/ess0101_00_env_props_dynamic.scn.20"),
        P("level/scene/ess/ess0101_00/ess0101_00_level.scn.20"), P("light/scene/ess/ess0101_00/ess0101_00_light_00.scn.20") }, 0);
    check(!k.tile, "Suval'hal Arena (lighting, level scene): variation");
    // Dhalsimer Temple With Banner: a sub-mesh and 12 new textures
    k = classify_stage_variant("ess0700_00", { P("environment/stage/resource/ess/ess0700_00/ess0700_00_03.mdf2.31"),
        P("environment/stage/resource/ess/ess0700_00/ess0700_00_03.mesh.230110883") }, 12);
    check(!k.tile, "Dhalsimer Temple With Banner (sub-mesh, 12 new files): variation");
    // Genbu Temple Night Time: a light scene and a mesh at a path of its own
    k = classify_stage_variant("ess0200_00", { P("environment/stage/resource/ess/ess0200_00/ess0000_00.mesh.230110883"),
        P("light/scene/ess/ess0200_00/ess0200_00_light_00.scn.20") }, 1);
    check(!k.tile, "Genbu Temple Night Time (light, mesh of another name): variation");
    // case and natives prefix do not matter
    k = classify_stage_variant("ESS0000_00", { "natives/STM/Product/Environment/Stage/Resource/ESS/ess0000_00/ESS0000_00.MESH.230110883" }, 0);
    check(k.tile, "upper-case path: still the arena mesh");
    k = classify_stage_variant("ess0000_00", {}, 25);
    check(k.tile, "a pak with 25 unknown files: tile");
    // Moonlit Wilderness' music options (11/12): the Training Room's battle music banks only. A variation's reason says music, not
    // lighting (such an option is handed to the added music before: stage_music_only, test_stage_music)
    k = classify_stage_variant("ess0000_00", { P("sound/wwise/bgm_battle_ess0000_00.sbnk.1.x64"), P("sound/wwise/bgm_battle_ess0000_00.spck.1.x64"),
        "natives/stm/streaming/product/sound/wwise/bgm_battle_ess0000_00.spck.1.x64" }, 0);
    check(!k.tile && k.reason == "music or sound files only", ("a music option: variation, its reason: " + k.reason).c_str());
    // SiRN Training Room's BGM options: the battle music container alone
    k = classify_stage_variant("ess0000_00", { P("sound/resource/snd_container/cnt_bgm/snd_cnt_bgm_battle_ess0000_00.user.2") }, 0);
    check(!k.tile && k.reason == "music or sound files only", "a BGM container option: \"music or sound files only\"");
    // a light scene with its sound: still lighting
    k = classify_stage_variant("ess0000_00", { P("sound/wwise/bgm_battle_ess0000_00.sbnk.1.x64"), P("light/scene/ess/ess0000_00/ess0000_00_light_00.scn.20") }, 0);
    check(!k.tile && k.reason.find("lighting") != std::string::npos, "music and a light scene: the lighting reason");

    printf("files a mod lends from other stages (04/12)\n");
    // SiRN Training Room: its Training Room group builds (scenes, arena mesh); its Metro City group is one spark effect
    check(stage_group_builds("ess0000_00", { P("environment/stage/resource/ess/ess0000_00/ess0000_00.mesh.230110883"),
                                             P("vfx/environment/ess/ess0000_00/scene/ess0000_00_000_00.scn.20") }),
          "SiRN, Training Room group: builds its stage");
    check(!stage_group_builds("ess0400_00", { P("vfx/environment/ess/ess0400_00/effecteditor/efd_10_ess0400_00_spark_000_00.efx.3474371") }),
          "SiRN, Metro City group (one effect): builds nothing");
    // SFV Dojo over the Training Room: Colosseo's three sky textures
    check(!stage_group_builds("ess1200_00", { P("light/skydome/ess1200_00/skybase_ess1200_00.tex.241101895"),
                                              P("light/skydome/ess1200_00/skymask_ess1200_00.tex.241101895") }),
          "SFV Dojo, Colosseo group (sky textures): builds nothing");
    // Old Town Market Alternate Lighting: a light scene alone is a variation of its stage, not a lent file
    check(stage_group_builds("ess0100_00", { P("light/scene/ess/ess0100_00/ess0100_00_light_00.scn.20") }),
          "a light scene alone: builds (a variation of its stage)");
    check(resource_folder("natives/stm/streaming/product/light/skydome/ess1200_00/skybase_ess1200_00.tex.241101895") ==
              "product/light/skydome/ess1200_00/", "folder of a streaming texture: product/light/skydome/ess1200_00/");
    check(resource_folder("Natives/STM/Product/VFX/Environment/ESS/ess0400_00/EffectEditor/efd.efx.3474371") ==
              "product/vfx/environment/ess/ess0400_00/effecteditor/", "folder: lower case, natives/stm/ left out");
    check(resource_folder("nofolder.tex") == "", "no folder: empty");
    check(may_name_files(P("light/scene/ess/ess0000_00/ess0000_00_light_00.scn.20")) && may_name_files(P("x/y.mdf2.31")) &&
              !may_name_files(P("x/y.tex.241101895")) && !may_name_files(P("x/y.mesh.230110883")),
          "scenes and materials are searched, textures and meshes are not");
    // what a scene holds: UTF-16LE paths in the game's case, lowered before the search
    auto lowered_utf16 = [](const std::string& s) {
        std::vector<uint8_t> out = { 0x52, 0x53, 0x5a, 0x00 };   // some binary first
        for (char c : s) { out.push_back(uint8_t(c >= 'A' && c <= 'Z' ? c + 32 : c)); out.push_back(0); }
        return out;
    };
    const auto scene = lowered_utf16("Product/Light/Skydome/ess1200_00/Skydome_ess1200_00.mdf2");
    check(data_names(scene, "product/light/skydome/ess1200_00/"), "a UTF-16 path names its folder");
    check(!data_names(scene, "product/light/skydome/ess0400_00/"), "another stage's folder: not named");
    const std::string ascii = "xx product/vfx/environment/ess/ess0400_00/effecteditor/efd.efx yy";
    check(data_names(std::vector<uint8_t>(ascii.begin(), ascii.end()), "product/vfx/environment/ess/ess0400_00/effecteditor/"),
          "an ASCII path names its folder");
    check(!data_names({}, "product/") && !data_names(scene, ""), "empty text or needle: nothing named");
}

void test_overrides() {
    printf("stage_slots.ini\n");
    std::vector<std::string> bad;
    auto list = parse_stage_overrides("\xEF\xBB\xBF; comment\n[SIRN Training Room]\nkind = Variation\n\n[Stage Lighting Overhaul-3258-1-0-1774283942.rar]\n"
                                      "kind=tile\n[Training Room Red]\nkind=variation\nname = Red Room\nfoo=bar\nkind=maybe\n# x\n[]\nloose\n", &bad);
    check(list.size() == 3, "three sections (an empty section name is refused)");
    check(list[0].kind == "variation" && list[0].name.empty(), "kind is case-insensitive, spaces trimmed");
    check(list[2].name == "Red Room" && list[2].kind == "variation", "name= kept as written");
    check(bad.size() == 4, "unknown key, bad kind value, empty section, a line outside a section: reported");
    const StageOverride* o = find_stage_override(list, "scbacd1e2e2cf", "SIRN Training Room", "SIRN Training Room.rar/SIRN Training Room");
    check(o == &list[0], "found by the mod's name");
    o = find_stage_override(list, "sd6f5bdab19f0", "Training Room Red", "Stage Lighting Overhaul-3258-1-0-1774283942.rar/Training Room Red");
    check(o == &list[2], "the last matching section wins (a pack, then one of its options)");
    o = find_stage_override(list, "s1ec9cc1c9515", "Training Room Green", "Stage Lighting Overhaul-3258-1-0-1774283942.rar/Training Room Green");
    check(o == &list[1], "found by the archive's name");
    auto l2 = parse_stage_overrides("[Stage Lighting Overhaul-3258-1-0-1774283942]\nkind=tile\n[s800c479d6d25]\nname=Null\n");
    check(find_stage_override(l2, "x", "y", "Stage Lighting Overhaul-3258-1-0-1774283942.rar/Fete Foraine") == &l2[0],
          "found by the archive's name without its extension");
    check(find_stage_override(l2, "s800c479d6d25", "NULSPACE", "NULSPACE-3564-1-0-1781025053.zip/NULSPACE") == &l2[1], "found by the key");
    check(find_stage_override(l2, "s1", "Other", "Other.zip/Other") == nullptr, "no section: the guess stays");
    check(parse_stage_overrides(kStageOverridesTemplate).empty(), "the template is all comments");
    // a tile's name tidied (11/12): a section keyed by the name shown before still names it
    auto l3 = parse_stage_overrides("[Suzaku Castle Over Training Room]\nname=Castle\n[King's Court Day Time]\nkind=variation\n");
    check(find_stage_override(l3, "s1", "Suzaku Castle Over Training Room", "Suzaku.zip/Suzaku Castle Over Training Room", "Suzaku Castle") == &l3[0],
          "a section by the mod's own name, the shown name tidied: found");
    check(find_stage_override(l3, "s2", "King's Court Over Training Room Day Time", "King.rar/King", "King's Court Day Time") == &l3[1],
          "a section by the tidied name (the alias): found");
}

// A stage mod's add-ons (11/12): found with their mod (an add-on is a look of the mod's tile, never a variation of the plain stage;
// a music option is since a track of the mod's series, test_stage_music); the tiles' names tidied
void test_addons() {
    printf("stage mods' add-ons (music options) and tile names\n");
    auto N = [](const char* source, const char* name, const char* addon_for, const char* requires_, bool dummy, bool sound,
                std::vector<std::string> stages, const char* bundle = "") {
        AddonNode n;
        n.source = source; n.name = name; n.addon_for = addon_for; n.requires_ = requires_; n.bundle = bundle;
        n.dummy = dummy; n.sound_only = sound; n.stages = std::move(stages);
        return n;
    };
    const std::vector<std::string> tr = { "ess0000_00" };
    std::vector<AddonNode> in = {
        N("Moonlit.zip", "Moonlit Wilderness", "", "", false, false, tr),                                            // 0
        N("Moonlit.zip", "05. Snowy Castle - Tekken 5", "Moonlit Wilderness", "Moonlit Wilderness", false, true, tr),  // 1
        N("SiRN.zip", "SiRN Training Room 1.1", "", "", false, false, { "ess0000_00", "ess0400_00" }, "SiRN Training Room"),   // 2
        N("SiRN.zip", "Choose Stage BGM", "SiRN Training Room", "", true, false, {}),                                 // 3
        N("SiRN.zip", "Intruder Alert BGM (Dynamic)", "Choose Stage BGM", "", false, true, tr),                       // 4
        N("SOTN.zip", "SOTN: Bloodlines", "", "", false, false, tr),                                                 // 5
        N("SOTN.zip", "Music - Bloodlines", "sotn: bloodlines", "", false, true, tr),                                 // 6: any case
        N("Pack.zip", "Arena", "", "", false, false, tr),                                                            // 7
        N("Pack.zip", "Arena Theme", "", "", false, true, tr),                                                       // 8: no note, sound only
        N("Extra.zip", "Moonlit Night Theme", "Moonlit Wilderness", "", false, true, tr),                             // 9: another archive
        N("Lone.zip", "Lone Theme", "Missing Stage", "", false, true, tr),                                           // 10: its mod is not here
        N("Need.zip", "Needs Framework", "", "Some Framework", false, false, tr),                                    // 11: Requires naming nothing
        N("Loop.zip", "P", "Q", "", false, true, tr), N("Loop.zip", "Q", "P", "", false, true, tr),                  // 12, 13: a loop
        N("Two.zip", "Day", "", "", false, false, tr), N("Two.zip", "Night", "", "", false, false, tr),               // 14, 15
        N("Two.zip", "Two Theme", "", "", false, true, tr),                                                          // 16: two mains: none
        N("Deep.zip", "Deep Remix", "05. Snowy Castle - Tekken 5", "", false, true, tr),                             // 17: add-on of an add-on
    };
    std::vector<std::string> why;
    const std::vector<int> p = stage_addon_parents(in, &why);
    check(p.size() == in.size(), "one answer per node");
    if (p.size() == in.size()) {
        check(p[0] == -1 && p[2] == -1 && p[5] == -1 && p[7] == -1, "the mods themselves: options of their own");
        check(p[1] == 0, "Moonlit's music (AddonFor and Requires): a look of Moonlit Wilderness");
        check(p[4] == 2, "SiRN's BGM: AddonFor a DummyMod title, whose AddonFor is the bundle's name: a look of SiRN Training Room");
        check(p[3] == -1, "the DummyMod title itself: no look");
        check(p[6] == 5, "SOTN's music, the name in another case: a look of SOTN: Bloodlines");
        check(p[8] == 7, "no note, sound files only, one other option in its archive: a look of that option");
        check(p[9] == 0, "AddonFor naming a mod of another archive that is installed: a look of it");
        check(p[10] == -2, "AddonFor naming a mod that is not installed: not offered");
        check(p[11] == -1, "Requires naming nothing installed: an option of its own");
        check(p[12] == -1 && p[13] == -1, "a loop of AddonFor: options of their own");
        check(p[16] == -1, "sound only next to two options: an option of its own");
        check(p[17] == 0, "an add-on of an add-on: a look of the mod");
        check(std::any_of(why.begin(), why.end(), [](const std::string& s) { return s.find("Missing Stage") != std::string::npos; }),
              "the add-on not offered: its line names the mod it needs");
    }
    check(tidy_tile_name("Suzaku Castle Over Training Room", "") == "Suzaku Castle", "tile name: \" Over Training Room\" at the end dropped");
    check(tidy_tile_name("King's Court Over Training Room Day Time", "") == "King's Court Day Time", "tile name: inside, dropped");
    check(tidy_tile_name("KOF XIV Geese Tower (over training room)", "") == "KOF XIV Geese Tower", "tile name: in parentheses, any case");
    check(tidy_tile_name("Temple Hideout Over Training Room-Daytime", "") == "Temple Hideout Daytime", "tile name: a dash after it");
    check(tidy_tile_name("SiRN Training Room 1.1", "SiRN Training Room") == "SiRN Training Room", "tile name: a version, a bundle name: the bundle");
    check(tidy_tile_name("Arena v2", "Arena Pack") == "Arena Pack", "tile name: \"v2\" is a version too");
    check(tidy_tile_name("SiRN Training Room 1.1", "") == "SiRN Training Room 1.1", "tile name: a version, no bundle: kept");
    check(tidy_tile_name("Stage 2", "Pack") == "Stage 2" && tidy_tile_name("KOF XIV", "Pack") == "KOF XIV", "tile name: a plain number is no version");
    check(tidy_tile_name("Over Training Room", "") == "Over Training Room" && tidy_tile_name("Dojo", "") == "Dojo" &&
              tidy_tile_name("Training Room Red", "") == "Training Room Red", "tile name: nothing left, or nothing to drop: kept");
    {   // Wael's game (11/12 run): three SiRN Training Room tiles, two King's Court ones; tidied names never merge two tiles
        const std::vector<TileName> t = {
            { 0, "SiRN Training Room 1.1", "SiRN Training Room" }, { 0, "SiRN Training Room", "SiRN Training Room" },
            { 0, "SIRN Training Room", "SIRN Training Room" }, { 0, "King's Court Over Training Room Day Time", "King's Court Day Time" },
            { 0, "King's Court Over Training Room Day Time", "King's Court Day Time" }, { 0, "King's Court Over Training Room", "King's Court" },
            { 40000, "Dojo Over Training Room", "Dojo" }, { 0, "Dojo", "Dojo" } };
        const auto n = tidy_without_clash(t);
        check(n[0] == "SiRN Training Room 1.1", "tile names: a tidied name another tile of its stage carries: kept as it was");
        check(n[1] == "SiRN Training Room" && n[2] == "SIRN Training Room", "tile names: the others unchanged");
        check(n[3] == "King's Court Day Time" && n[4] == "King's Court Day Time" && n[5] == "King's Court",
              "tile names: two tiles of one name before: both tidied; no clash: tidied");
        check(n[6] == "Dojo", "tile names: a clash on another stage is none");
        const std::vector<TileName> u = { { 0, "Arena 1.1", "Arena" }, { 0, "Arena Over Training Room", "Arena" } };
        const auto m = tidy_without_clash(u);
        check(m[0] == "Arena 1.1" && m[1] == "Arena Over Training Room", "tile names: two tiles tidied to one name: both kept");
    }
}

// A game texture of a solid colour (RGBA8, or BC1 built by our own encoder) converted to our preview and thumbnail.
void test_pictures() {
    printf("menu pictures\n");
    auto rgba_tex = [](int w, int h, uint8_t r, uint8_t g, uint8_t b) {
        std::vector<uint8_t> t(56 + (size_t)w * h * 4, 0);
        memcpy(t.data(), "TEX\0", 4);
        int32_t ver = 241101895, fmt = 28, pitch = w * 4, size = w * h * 4;
        int64_t off = 56;
        memcpy(t.data() + 4, &ver, 4);
        uint16_t W = (uint16_t)w, H = (uint16_t)h;
        memcpy(t.data() + 8, &W, 2);
        memcpy(t.data() + 10, &H, 2);
        t[14] = 1; t[15] = 16;
        memcpy(t.data() + 16, &fmt, 4);
        memcpy(t.data() + 40, &off, 8);
        memcpy(t.data() + 48, &pitch, 4);
        memcpy(t.data() + 52, &size, 4);
        for (size_t i = 0; i < (size_t)w * h; ++i) { t[56 + i * 4] = r; t[57 + i * 4] = g; t[58 + i * 4] = b; t[59 + i * 4] = 255; }
        return t;
    };
    auto dims = [](const std::vector<uint8_t>& t, int& w, int& h, int& fmt) {
        w = h = fmt = 0;
        if (t.size() < 56) return;
        uint16_t W, H;
        memcpy(&W, t.data() + 8, 2); memcpy(&H, t.data() + 10, 2); memcpy(&fmt, t.data() + 16, 4);
        w = W; h = H;
    };
    std::vector<uint8_t> out, rgba;
    std::string err;
    int w, h, fmt;
    check(make_stage_tex_from_game_tex(rgba_tex(1024, 256, 200, 40, 40), false, out, err), "RGBA8 4:1 picture -> preview");
    dims(out, w, h, fmt);
    check(w == 2048 && h == 512 && fmt == 72 && out.size() == 56 + 524288, "preview: 2048x512 BC1 sRGB, one level (the vanilla layout)");
    check(decode_game_tex_rgba(out, rgba, w, h, err) && w == 2048 && h == 512 && rgba[0] > 150 && rgba[1] < 90,
          "our BC1 decodes back to the colour");
    std::vector<uint8_t> bc1;
    check(make_stage_tex_from_game_tex(rgba_tex(128, 256, 10, 200, 10), true, bc1, err), "RGBA8 1:2 picture -> thumbnail");
    dims(bc1, w, h, fmt);
    check(w == 128 && h == 256 && fmt == 72, "thumbnail: 128x256 BC1");
    check(make_stage_tex_from_game_tex(rgba_tex(1920, 1080, 1, 2, 3), true, bc1, err), "16:9 picture -> thumbnail (cut like a screenshot)");
    std::vector<uint8_t> broken = rgba_tex(64, 64, 1, 1, 1);
    int64_t beyond = 1 << 20;
    memcpy(broken.data() + 40, &beyond, 8);
    check(!make_stage_tex_from_game_tex(broken, false, out, err) && err.find("not in the file") != std::string::npos,
          "a streaming base file (mip 0 outside the file) is refused");
    {   // a texture whose table is broken, written again (24/12: a stage mod's own, left out, was waited for forever)
        // 8x8 BC1, 4 levels, rows 256 bytes apart: level 0 two rows, then one each; level 1 declares two rows, the last is cut short
        auto cut_tex = [] {
            std::vector<uint8_t> t(40 + 16 * 4, 0);
            memcpy(t.data(), "TEX\0", 4);
            const uint16_t side = 8;
            const int32_t bc1_srgb = 72;
            memcpy(t.data() + 8, &side, 2); memcpy(t.data() + 10, &side, 2);
            t[14] = 1; t[15] = 4 * 16;
            memcpy(t.data() + 16, &bc1_srgb, 4);
            const int32_t sizes[4] = { 512, 512, 256, 256 };
            uint64_t off = t.size();
            for (int i = 0; i < 4; ++i) {
                const int32_t pitch = 256;
                memcpy(t.data() + 40 + 16 * i, &off, 8); memcpy(t.data() + 48 + 16 * i, &pitch, 4); memcpy(t.data() + 52 + 16 * i, &sizes[i], 4);
                off += sizes[i];
            }
            t.resize(size_t(off) - 16, 7);
            return t;
        };
        std::vector<uint8_t> t = cut_tex();
        int fixed = 0;
        check(texture_mip_check(t, true, &fixed) == 1 && t == cut_tex(), "broken mip table: seen, no repair of the header alone");
        check(texture_rebuild(t) && texture_mip_check(t, false, nullptr) == 0 && t.size() == 40 + 64 + 512 + 3 * 256, "written again: a clean table, the file as long as it says");
        check(t[40 + 64] == 7 && t[40 + 64 + 256 + 15] == 7 && t[40 + 64 + 512] == 7, "its pictures kept");
        std::vector<uint8_t> away = cut_tex(), before;
        const uint64_t past = 1 << 20;
        memcpy(away.data() + 40, &past, 8);
        before = away;
        check(!texture_rebuild(away) && away == before, "a streaming base file (level 0 elsewhere): left as it is");
        std::vector<uint8_t> text = { 'a', 'b' };
        check(!texture_rebuild(text), "not a texture: left as it is");
    }
    std::vector<uint8_t> odd = rgba_tex(64, 64, 1, 1, 1);
    int32_t bc6 = 95;
    memcpy(odd.data() + 16, &bc6, 4);
    check(!make_stage_tex_from_game_tex(odd, false, out, err) && err.find("unsupported") != std::string::npos, "BC6H is refused");
    check(!make_stage_tex_from_game_tex(std::vector<uint8_t>(10, 0), false, out, err), "garbage is refused");
}

// Title packs: the split of a pack's files, settings.json, the keys, the order and the choice.
void test_titles() {
    printf("title packs\n");
    using namespace title_slots;
    const char* part = "natives/stm/streaming/product/gui/gm/ui10000/part/";
    check(is_title_file(std::string(part) + "title_start.mov.1") && is_title_file(std::string(part) + "title_loop.mov.1"),
          "title_start / title_loop movies: title files");
    check(is_title_file("NATIVES/STM/Streaming/Product/GUI/GM/UI10000/Part/Title_End.mov.1"), "any case: still a title file");
    check(!is_title_file("natives/stm/product/gui/gm/ui10000/ui10001.gui.530035") &&
          !is_title_file("natives/stm/product/gui/gm/ui10000/part/re logo animation.mov.1.x64") &&
          !is_title_file("natives/stm/product/gui/gm/ui10000/part/tex_title_logo.tex.241101895") &&
          !is_title_file("natives/stm/product/sound/wwise/re_logo.sbnk.1.x64"),
          "boot screens, logo textures (even tex_title_*), re_logo.sbnk: startup files");
    const std::string music = "natives/stm/product/sound/wwise/ui_title_m.sbnk.1.x64",
                      narrator = "natives/stm/product/sound/wwise/narration_title_m.sbnk.1.x64";
    check(is_title_file(music) && is_title_file(narrator) && is_title_file("natives/stm/product/sound/wwise/ui_title_es.sbnk.1.x64") &&
          is_title_file("NATIVES/STM/PRODUCT/SOUND/WWISE/Narration_Title_ES.SBNK.1.X64"),
          "the title's sound banks (music, narrator, their event banks; any case): title files");
    check(is_title_sound(music) && !is_title_movie(music) && is_title_movie(std::string(part) + "title_end.mov.1") &&
          !is_title_sound(std::string(part) + "title_end.mov.1"), "a bank is a title sound, not a title movie, and the other way round");
    check(!is_title_file("natives/stm/product/sound/wwise/ui_startmenu_cmn_m.sbnk.1.x64") &&
          !is_title_file("natives/stm/streaming/product/sound/wwise/bgm_ac01001.spck.1.x64") &&
          !is_title_file("natives/stm/product/sound/wwise/title/ui_x.sbnk.1.x64") &&
          !is_title_file("natives/stm/product/sound/resource/snd_container/cnt_ui/snd_cnt_ui_title.user.2"),
          "other banks, a package, a bank in a sub folder, the title's sound container: not title files");
    check(private_title_path("t0123456789ab", music) == "natives/stm/_titleslots/t0123456789ab/product/sound/wwise/ui_title_m.sbnk.1.x64" &&
          resource_file_of(music).empty(), "a bank's copy: under natives/stm/_titleslots/<key>/, no resource file (not streamed)");
    {
        size_t banks = 0, movies = 0;
        for (auto& p : known_paths()) { banks += is_title_sound(p); movies += is_title_movie(p); }
        check(banks == 4 && movies == 3 && !is_title_file("natives/stm/product/sound/wwise/re_logo.sbnk.1.x64"),
              "known paths: the 3 movies and the 4 title banks are title files (a .pak pack's banks are named)");
    }

    Settings st = parse_settings("\xEF\xBB\xBF{\n    \"display_nsfw\": false,\n    \"online_outfit\": \"Outfit 1\",\n"
                                 "    \"nested\": { \"title_pack\": \"no\", \"a\": [1, {\"b\": \"}\"}] },\n"
                                 "    \"esc\": \"a \\\"quoted\\\" }, value\",\n    \"title_pack\": \"t0123456789ab\",\n"
                                 "    \"skip_intro\": true,\n    \"n\": -1.5e3\n}\n");
    check(st.pack == "t0123456789ab" && st.skip_intro, "settings.json: both keys read past other keys, nested values, escapes");
    st = parse_settings("{\"select_options_key\": \"C\"}");
    check(st.pack.empty() && !st.skip_intro, "keys missing: the game's own title, intro kept");
    st = parse_settings("");
    check(st.pack.empty() && !st.skip_intro, "empty file: the defaults");
    st = parse_settings("not json {\"title_pack\": \"random\"}");
    check(st.pack.empty(), "not an object: the defaults");
    st = parse_settings("{\"title_pack\": 3, \"skip_intro\": \"yes\"}");
    check(st.pack.empty() && !st.skip_intro, "keys of another type: their defaults");
    st = parse_settings("{\"title_pack\": \"random\", \"skip_intro\": tr");
    check(st.pack == "random" && !st.skip_intro, "a text cut short keeps what came before");
    st = parse_settings("{\"skip_intro\":true,\"title_pack\":\"\\u0074abc\"}");
    check(st.pack == "tabc" && st.skip_intro, "no spaces, \\u escape");

    check(pack_key("a") == "taf63dc4c8601", "key: \"t\" + 12 hex digits of FNV-1a 64 (test vector of \"a\")");
    check(pack_key("Ryu Title.zip") == pack_key("RYU TITLE.ZIP") && pack_key("Ryu Title.zip") != pack_key("Ken Title.zip"),
          "key: case-insensitive, one per source");
    check(pack_key("Pack.zip/Option A") != pack_key("Pack.zip/Option B"), "key: one per option of a bundle");

    auto mk = [](const char* name, size_t title, size_t startup) {
        Pack p;
        p.name = name;
        p.source = std::string(name) + ".zip";
        p.key = pack_key(p.source);
        p.title_files = title;
        p.startup_files = startup;
        return p;
    };
    std::vector<Pack> packs = { mk("beta", 3, 0), mk("Alpha", 3, 6), mk("alpha 2", 2, 0), mk("Logos only", 0, 6) };
    std::stable_sort(packs.begin(), packs.end(), pack_before);
    check(packs[0].name == "Alpha" && packs[1].name == "alpha 2" && packs[2].name == "beta" && packs[3].name == "Logos only",
          "registry order: by name, case-insensitive");
    Settings s;
    Choice c = resolve_choice(packs, s, 0);
    check(c.title < 0 && c.startup < 0 && !c.random && !c.unknown, "nothing set: the game's own title, nothing written");
    s.skip_intro = true;
    c = resolve_choice(packs, s, 0);
    check(c.title < 0 && c.startup == 0, "own title + skip_intro: the first pack's startup files");
    s.pack = packs[2].key;
    c = resolve_choice(packs, s, 0);
    check(c.title == 2 && c.startup == 0, "a pack without startup files + skip_intro: the first pack's that has some");
    s.pack = packs[1].key;
    s.skip_intro = false;
    c = resolve_choice(packs, s, 0);
    check(c.title == 1 && c.startup < 0, "a pack's key: its title files only");
    s.pack = " " + std::string("T") + packs[0].key.substr(1) + " ";
    s.skip_intro = true;
    c = resolve_choice(packs, s, 0);
    check(c.title == 0 && c.startup == 0, "a key in upper case, with spaces: found; skip_intro: its own startup files");
    s.pack = "t000000000000";
    c = resolve_choice(packs, s, 0);
    check(c.title < 0 && c.unknown && c.startup == 0, "an unknown key: the game's own title (reported)");
    s.pack = "Random";
    s.skip_intro = false;
    bool drawn[4] = {};
    for (uint64_t r = 0; r < 12; ++r) {
        c = resolve_choice(packs, s, r);
        if (c.title >= 0) drawn[c.title] = true;
        if (!c.random || c.title < 0) drawn[3] = true;
    }
    check(drawn[0] && drawn[1] && drawn[2] && !drawn[3], "random: every pack with title files can be drawn, never one without");
    c = resolve_choice({}, s, 7);
    check(c.random && c.title < 0 && c.startup < 0, "random without packs: the game's own title");

    // Random's mosaic: the layout with the largest 16:9 places, then the fewest empty ones, then the most columns
    auto lay_is = [](int n, int cols, int rows) { const MosaicLayout l = title_mosaic_layout(n); return l.cols == cols && l.rows == rows; };
    check(lay_is(1, 1, 1) && title_mosaic_layout(1).place_w == 1920, "mosaic: 1 picture, the whole screen");
    check(lay_is(2, 2, 1) && lay_is(3, 2, 2) && lay_is(4, 2, 2), "mosaic: 2 side by side, 3 and 4 on 2 x 2");
    check(lay_is(5, 3, 2) && lay_is(6, 3, 2), "mosaic: 5 and 6 on 3 columns x 2 rows");
    check(lay_is(7, 3, 3) && lay_is(8, 3, 3) && lay_is(9, 3, 3) && lay_is(10, 4, 3), "mosaic: 7 to 9 on 3 x 3, 10 on 4 x 3");
    bool fits = true;
    for (int n = 1; n <= 40; ++n) {
        const MosaicLayout l = title_mosaic_layout(n);
        fits = fits && l.cols * l.rows >= n && l.cols * l.place_w <= 1920 && l.rows * l.place_h <= 1080 && l.place_h * 16 == l.place_w * 9 &&
               l.cell_w == l.place_w - 2 * TITLE_MOSAIC_GAP;
    }
    check(fits, "mosaic: 1 to 40 pictures, every place 16:9, all of them on the screen");

    // Random's bag: every key once per round, never twice in a row across rounds, dropped keys gone, kept through its text
    const std::vector<std::string> keys = { "ta", "tb", "tc", "td", "te" };
    Bag bag;
    uint32_t seed = 12345;
    auto rnd = [&] { seed = seed * 1664525u + 1013904223u; return seed >> 8; };
    bool rounds_ok = true, no_repeat = true;
    std::string prev;
    for (int round = 0; round < 6; ++round) {
        std::vector<std::string> seen;
        for (size_t i = 0; i < keys.size(); ++i) {
            const std::string k = bag_next(bag, keys, rnd);
            no_repeat = no_repeat && k != prev;
            prev = k;
            seen.push_back(k);
            if (round == 3 && i == 1) bag = parse_bag(bag_text(bag));   // a new launch in the middle of a round
        }
        std::sort(seen.begin(), seen.end());
        rounds_ok = rounds_ok && seen == keys;
    }
    check(rounds_ok && no_repeat, "random bag: each round shows every pack once, never the same twice in a row, through a relaunch");
    Bag b2;
    b2.left = { "ta", "tz", "tb" };
    const std::vector<std::string> pool2 = { "ta", "tb" };
    const std::string k1 = bag_next(b2, pool2, rnd), k2 = bag_next(b2, pool2, rnd);
    check(k1 == "ta" && k2 == "tb" && b2.left.empty(), "random bag: a pack removed from title_mods leaves the bag");
}

// UI packs: modinfo.ini, the keys and paths, Fluffy's tree (shortened from FG Artwork 2.05, Comic Art 2.05a and the Loading
// Animations, 10/11), the winners, what is served, settings.json's ui_choices, the registry, the plugin's overrides.
void test_ui() {
    printf("UI packs\n");
    using namespace ui_slots;

    ModInfo m = parse_modinfo("\xEF\xBB\xBFname= Dhalsim Token Loading \r\nAuthor = BrewedVFX\r\ndescription=Replaces Ryu\x92s loading screen\r\n"
                              "category=!Characters > Multiple\r\ncategory=BattleHUD\r\nDummyMod= True\r\nMenuPriority=8\r\nAddonFor= XX) Other\r\n; name=no\r\n");
    check(m.name == "Dhalsim Token Loading" && m.author == "BrewedVFX" && m.addon_for == "XX) Other" && m.dummy && m.priority == 8,
          "modinfo: keys in any case, spaces round keys and values trimmed");
    check(m.categories.size() == 2 && m.categories[1] == "BattleHUD", "modinfo: category repeats");
    check(m.description == "Replaces Ryu\xE2\x80\x99s loading screen", "modinfo: Windows-1252 text made UTF-8 (typographic apostrophe)");
    check(to_utf8("Caf\xC3\xA9 \xE2\x80\x99") == "Caf\xC3\xA9 \xE2\x80\x99", "modinfo: UTF-8 text kept as it is");
    m = parse_modinfo("name=A\nDummyMod=false\nMenuPriority=-2\n");
    check(!m.dummy && m.priority == -2, "modinfo: DummyMod=false, a negative MenuPriority");

    check(node_id("a") == "naf63dc4c8601" && pack_key("a") == "uaf63dc4c8601", "keys: \"n\" / \"u\" + 12 hex digits of FNV-1a 64 (\"a\")");
    check(node_id("FG.zip/FG Artwork 2.05/001) FG Default") == node_id("fg.zip/fg artwork 2.05/001) fg default"), "keys: any case");
    check(node_id("FG.zip/A") != node_id("FG.zip/B") && node_id("FG.zip/A") != node_id("FG (1).zip/A"), "keys: one per source and node folder");
    check(private_path("u1", "n2", "natives/stm/product/gui/x.tex.241101895") == "natives/stm/_uislots/u1/n2/product/gui/x.tex.241101895" &&
          private_path("u1", "n2", "natives/stm/streaming/product/gui/x.tex.241101895") == "natives/stm/streaming/_uislots/u1/n2/product/gui/x.tex.241101895",
          "private paths, a streamed file's under streaming/");
    check(game_path("natives/STM/product/GUI/x.tex.241101895") == "natives/stm/_uislots/game/product/GUI/x.tex.241101895", "the game's own copy, the case kept");
    check(texture_resource("natives/stm/product/GUI/cmn/ui01900/part/tex_loading_IAM.tex.241101895") == "product/GUI/cmn/ui01900/part/tex_loading_IAM.tex" &&
          texture_resource("natives/STM/product/a/b.tex.241101895.X64") == "product/a/b.tex",
          "a texture's resource path: no natives/stm/, no version or platform suffix, the case kept");
    check(texture_resource("natives/stm/streaming/product/a/b.tex.241101895").empty() && texture_resource("natives/stm/product/a/b.pfb.17").empty() &&
          texture_resource("natives/stm/product/a.tex.d/uvs_loading.uvs.7").empty(), "not a texture, or its streamed half: no resource path");

    auto F = [](const char* path, const char* ini, std::vector<uint64_t> files) {
        Found f;
        f.path = path;
        f.info = parse_modinfo(ini);
        f.files = std::move(files);
        return f;
    };
    const uint64_t A1 = 101, A2 = 102, A3 = 103, CT = 109;   // FG's Arcade, Practice, Versus banners, the controller icon
    std::vector<Found> in = {
        F("FG.zip/FG/000) FG Artwork", "name= FG Artwork\nDummyMod=True\n", {}),
        F("FG.zip/FG/001) FG Default", "name= Default Set\nAddonFor= FG Artwork\n", { A1, A2, A3, CT }),
        F("FG.zip/FG/020) FG Optional", "name= FG Optional\nAddonFor= FG Artwork\nDummyMod=True\n", {}),
        F("FG.zip/FG/023) Arcade", "name= 1) Arcade\nAddonFor= FG Optional\nDummyMod=True\n", {}),
        F("FG.zip/FG/024) Practice", "name= 2) Practice\nAddonFor= FG Optional\nDummyMod=True\n", {}),
        F("FG.zip/FG/Comic FG ttt Luke", "name=Luke\nAddonFor= 1) Arcade\nMenuPriority=7\n", { A1 }),
        F("FG.zip/FG/Comic FG ttt Ryu", "name=Ryu Story\nAddonFor= 1) Arcade\nMenuPriority=8\n", { A1 }),
        F("FG.zip/FG/Comic FG ttt Dark", "name=Dark Reign\nAddonFor= 1) Arcade\nMenuPriority=9\n", { A1 }),
        F("FG.zip/FG/Comic FG ttt Art", "name=Illustration Contest 2nd\nAddonFor= 1) Arcade\nMenuPriority=9\n", { A1 }),
        F("FG.zip/FG/Comic FG uuu Zen", "name=Ryu Zen\nAddonFor= 2) Practice\n", { A2 }),
        F("FG.zip/FG/Comic FG uuu Peace", "name=Peace Out\nAddonFor= 2) Practice\n", { A2 }),
        F("Extra.rar/Arcade Akuma", "name=Akuma\nAddonFor=1) ARCADE\n", { A1 }),    // another archive, the name in another case
        F("Comic.rar/Comic Art Bundle/Comic Art", "name=Comic Art Portraits (Arjun Update)\nDummyMod= True\nauthor=brewedVFX\n", {}),
        F("Comic.rar/Comic Art Bundle/Remove Cart", "name=Remove Cart\nMenuPriority=0\nAddonFor=Comic Art Portraits (Arjun Update)\n", { 201 }),
        F("Comic.rar/Comic Art Bundle/BattleHud", "name=BattleHud & Battlehub\nMenuPriority=8\nAddonFor=Comic Art Portraits (Arjun Update)\n", { 202, 203 }),
        F("Comic.rar/Comic Art Bundle/Select", "name=Character Select\nMenuPriority=9\nAddonFor=Comic Art Portraits (Arjun Update)\n", { 204 }),
        F("Dhalsim Loading.zip/Dalsim Loading", "name= Dhalsim Token Loading\nAddonFor= XX) Other\ncategory=!Other > Misc\n", { 301 }),
        F("Chun Loading.zip/ChunLi Loading", "name=Chun-Li Token Loading\n", { 301 }),
        F("Ingrid 8.zip/Ingrid Loading", "name=Ingrid Loading\n", { 301, 302 }),
        F("Ingrid.zip/Ingrid Loading", "name=Ingrid Loading\n", { 301 }),
    };
    std::vector<std::string> notes;
    const std::vector<Pack> packs = build_packs(in, &notes);
    auto pack_named = [&](const std::string& n) -> const Pack* { for (auto& p : packs) if (p.name == n) return &p; return nullptr; };
    auto node_in = [](const Pack* p, const std::string& n) -> const Node* {
        if (p) for (auto& x : p->nodes) if (x.name == n) return &x;
        static const Node none;
        return &none;
    };
    const Pack* fg = pack_named("FG Artwork");
    const Pack* comic = pack_named("Comic Art Portraits (Arjun Update)");
    const Pack* loading = pack_named("Loading");
    check(packs.size() == 3 && comic == &packs[0] && fg == &packs[1] && loading == &packs[2], "three packs, by name: Comic Art, FG Artwork, the Loadings gathered");
    std::string order;
    if (fg) for (auto& nd : fg->nodes) order += nd.name + ":" + std::to_string(nd.depth) + ";";
    check(order == "FG Artwork:0;Default Set:1;FG Optional:1;1) Arcade:2;Dark Reign:3;Illustration Contest 2nd:3;Ryu Story:3;Luke:3;Akuma:3;"
                   "2) Practice:2;Peace Out:3;Ryu Zen:3;",
          "display order: depth first, options by MenuPriority then name before sub groups by name");
    const Node* arcade = node_in(fg, "1) Arcade");
    check(node_in(fg, "Akuma")->parent == arcade->id && node_in(fg, "Akuma")->depth == 3, "AddonFor across archives, any case: under 1) Arcade");
    bool arcade_one = true;
    for (const char* n : { "Dark Reign", "Illustration Contest 2nd", "Ryu Story", "Luke", "Akuma" })
        arcade_one = arcade_one && node_in(fg, n)->one && node_in(fg, n)->group == arcade->id;
    check(arcade_one && node_in(fg, "Peace Out")->one && node_in(fg, "Peace Out")->group == node_in(fg, "2) Practice")->id,
          "options of a parent that write the same file: one-of groups, their parent's id");
    check(!node_in(fg, "Default Set")->one && !node_in(fg, "Default Set")->title && node_in(fg, "FG Optional")->title && arcade->title,
          "the preset (Default Set) is a box; DummyMods are titles");
    order.clear();
    if (comic) for (auto& nd : comic->nodes) order += nd.name + (nd.title ? "#" : nd.one ? "(o)" : "[]") + ";";
    check(order == "Comic Art Portraits (Arjun Update)#;Character Select[];BattleHud & Battlehub[];Remove Cart[];", "add-ons that share nothing: boxes, by MenuPriority");
    bool gathered = loading && loading->gathered && loading->nodes.size() == 4 && loading->key == pack_key("Chun Loading.zip/ChunLi Loading");
    if (loading) for (auto& nd : loading->nodes) gathered = gathered && nd.depth == 0 && nd.parent.empty() && nd.one && nd.group == loading->key;
    check(gathered, "roots that write the same file (an unknown AddonFor among them): one pack, a one-of group keyed by the pack");
    check(std::any_of(notes.begin(), notes.end(), [](const std::string& s) { return s.find("XX) Other") != std::string::npos; }),
          "an AddonFor that names no node is reported");

    // the same archives downloaded again (other contents, other order): the same keys
    std::vector<Found> again(in.rbegin(), in.rend());
    for (auto& f : again) { for (auto& h : f.files) h += 1000; f.info.description = "v2"; }
    const std::vector<Pack> packs2 = build_packs(again);
    bool same = packs2.size() == packs.size();
    for (size_t i = 0; same && i < packs.size(); ++i) {
        same = packs2[i].key == packs[i].key && packs2[i].nodes.size() == packs[i].nodes.size();
        for (size_t k = 0; same && k < packs[i].nodes.size(); ++k)
            same = packs2[i].nodes[k].id == packs[i].nodes[k].id && packs2[i].nodes[k].group == packs[i].nodes[k].group;
    }
    check(same, "a new download of the same files: the same pack keys, node ids and groups");

    // a name in two archives: the parent in the same archive first, else the first by path
    const std::vector<Pack> dup = build_packs({
        F("A.zip/Root", "name=Root\nDummyMod=True\n", {}), F("A.zip/Opt", "name=Optional\nAddonFor=Root\nDummyMod=True\n", {}),
        F("B.zip/Root", "name=Root\nDummyMod=True\n", {}), F("B.zip/Opt", "name=Optional\nAddonFor=Root\nDummyMod=True\n", {}),
        F("B.zip/X", "name=X\nAddonFor=Optional\n", { 1 }), F("A.zip/Y", "name=Y\nAddonFor=Optional\n", { 2 }),
        F("C.zip/Z", "name=Z\nAddonFor=Optional\n", { 3 }) });
    auto parent_of = [](const std::vector<Pack>& ps, const std::string& n) {
        for (auto& p : ps) for (auto& x : p.nodes) if (x.name == n) return x.parent;
        return std::string("?");
    };
    check(dup.size() == 2 && parent_of(dup, "X") == node_id("B.zip/Opt") && parent_of(dup, "Y") == node_id("A.zip/Opt") &&
          parent_of(dup, "Z") == node_id("A.zip/Opt"), "a name in two archives: the same archive's node, else the first");

    // a loop of AddonFor, AddonFor naming itself, a DummyMod with files, a pack with nothing to tick
    notes.clear();
    const std::vector<Pack> odd = build_packs({
        F("L.zip/P", "name=P\nAddonFor=Q\n", { 1 }), F("L.zip/Q", "name=Q\nAddonFor=P\n", { 2 }),
        F("M.zip/T", "name=Only a title\nDummyMod=True\n", { 5 }), F("N.zip/S", "name=Self\nAddonFor=Self\n", { 6 }) }, &notes);
    check(odd.size() == 2 && odd[0].name == "P" && odd[0].nodes.size() == 2 && odd[0].nodes[1].parent == odd[0].nodes[0].id && odd[1].name == "Self",
          "a loop of AddonFor is cut, AddonFor naming itself is a root");
    check(notes.size() == 4, "reported: the loop, the name that is no node, the DummyMod's files, the pack with nothing to tick");

    // two one-of groups under one parent (one of them transitive), and a box
    const std::vector<Pack> two = build_packs({
        F("G.zip/R", "name=R\nDummyMod=True\n", {}),
        F("G.zip/a1", "name=a1\nAddonFor=R\n", { 1 }), F("G.zip/a2", "name=a2\nAddonFor=R\n", { 1 }),
        F("G.zip/b1", "name=b1\nAddonFor=R\n", { 2 }), F("G.zip/b2", "name=b2\nAddonFor=R\n", { 2, 3 }), F("G.zip/b3", "name=b3\nAddonFor=R\n", { 3 }),
        F("G.zip/c", "name=c\nAddonFor=R\n", { 4 }) });
    bool groups = two.size() == 1 && two[0].nodes.size() == 7;
    if (groups) {
        auto& v = two[0].nodes;
        groups = v[1].group == v[0].id && v[2].group == v[0].id && v[3].group == v[3].id && v[4].group == v[3].id && v[5].group == v[3].id &&
                 !v[6].one && v[6].group.empty();
    }
    check(groups, "two one-of groups under one parent (files shared transitively): the parent's id, then the first member's");

    auto gname = [&](std::vector<Found> v) { const auto p = build_packs(v); return p.size() == 1 ? p[0].name : std::string("?"); };
    check(gname({ F("x.zip/a", "name=Comic Art Portraits - Ingrid\n", { 1 }), F("y.zip/b", "name=Comic Art Portraits - Yasmine\n", { 1 }) }) == "Comic Art Portraits",
          "gathered pack's name: the words the names start with");
    check(gname({ F("x.zip/a", "name=Alpha\ncategory=!Other > Misc\n", { 1 }), F("y.zip/b", "name=Beta\ncategory=Foo\ncategory=!Other > Misc\n", { 1 }) }) == "Misc",
          "gathered pack's name: else a category they all have");
    check(gname({ F("y.zip/b", "name=Beta\n", { 1 }), F("x.zip/a", "name=Alpha\n", { 1 }) }) == "Alpha", "gathered pack's name: else the first name");

    // what each option serves: real hash -> a copy of its own (fake hashes)
    auto copy_of = [](size_t order_in_pack, uint64_t real) { return real * 1000 + order_in_pack; };
    auto served_of = [&](const std::vector<Pack>& ps, const std::vector<Found>& found) {
        std::vector<Served> out;
        for (size_t pi = 0; pi < ps.size(); ++pi) {
            for (size_t k = 0; k < ps[pi].nodes.size(); ++k) {
                const Node& nd = ps[pi].nodes[k];
                if (nd.title) continue;
                Served s{ ps[pi].key, nd.id, nd.depth, int(k), {}, int(pi) };
                for (uint64_t h : found[nd.found].files) s.files.push_back({ h, copy_of(k, h) });
                std::sort(s.files.begin(), s.files.end());
                out.push_back(std::move(s));
            }
        }
        return out;
    };
    const std::vector<Served> opts = served_of(packs, in);
    auto at = [&](const Pack* p, const char* name) { for (size_t k = 0; p && k < p->nodes.size(); ++k) if (p->nodes[k].name == name) return k; return size_t(0); };
    auto id = [&](const Pack* p, const char* name) { return node_in(p, name)->id; };
    auto get = [](const HashMap& w, uint64_t h) { for (auto& e : w) if (e.first == h) return e.second; return uint64_t(0); };
    const std::string fgk = fg ? fg->key : std::string(), ck = comic ? comic->key : std::string();
    Choices launch;
    launch[fgk] = { id(fg, "Default Set"), id(fg, "Dark Reign") };
    const HashMap w = winners(opts, launch);
    check(w.size() == 4 && get(w, A1) == copy_of(at(fg, "Dark Reign"), A1) && get(w, A2) == copy_of(at(fg, "Default Set"), A2) &&
          get(w, CT) == copy_of(at(fg, "Default Set"), CT), "the deepest ticked option wins a file (Dark Reign over the Default Set's banner)");
    Choices both;
    both[fgk] = { id(fg, "Dark Reign"), id(fg, "Luke") };
    check(get(winners(opts, both), A1) == copy_of(at(fg, "Luke"), A1), "at the same depth, the later in display order");
    check(winners(opts, {}).empty(), "nothing ticked: nothing");
    Choices bad;
    bad["u000000000000"] = { id(fg, "Dark Reign") };
    bad[fgk] = { "n000000000000", arcade->id };
    check(winners(opts, bad).empty() && applied(packs, bad).empty(), "an unknown pack, an unknown id, a title: nothing ticked");
    Choices mixed;
    mixed[fgk] = { id(fg, "Dark Reign"), "nzz", id(fg, "Default Set") };
    check(applied(packs, mixed)[fgk] == std::vector<std::string>{ id(fg, "Default Set"), id(fg, "Dark Reign") }, "applied: the options named, in display order");

    const HashMap written = w;                              // the launch wrote its winners at the real paths
    const HashMap game = { { A1, 9001 }, { A2, 9002 }, { CT, 9009 } };   // the game's own copies (none of A3: not in its pak)
    check(serve(opts, launch, written, game).empty(), "the launch's own choices: nothing served (the real paths hold them)");
    const HashMap none = serve(opts, {}, written, game);
    check(none == HashMap{ { A1, 9001 }, { A2, 9002 }, { CT, 9009 } }, "nothing ticked any more: the game's own copies (none where the game has no copy)");
    Choices other;
    other[fgk] = { id(fg, "Default Set"), id(fg, "Ryu Story") };
    check(serve(opts, other, written, game) == HashMap{ { A1, copy_of(at(fg, "Ryu Story"), A1) } }, "another option of the group: its copy, for that file only");
    Choices more = launch;
    more[ck] = { id(comic, "Character Select") };
    check(serve(opts, more, written, game) == HashMap{ { 204, copy_of(at(comic, "Character Select"), 204) } }, "a file the launch did not write, ticked now: its copy");

    const std::map<uint64_t, std::string> names = { { A1, "product/gui/a1.tex" }, { 9001, "_uislots/game/product/gui/a1.tex" }, { A2, "product/gui/a2.tex" } };
    check(overrides_text(none, names) == "product/gui/a1.tex\t_uislots/game/product/gui/a1.tex\n" && overrides_text({}, names).empty(),
          "overrides: one line per texture served, the real resource and the one shown instead");

    // roots gathered only when they are alternatives: the Jaccard index of their trees' files 1/2 or more (in game 10/11, sharing
    // any file put Round Announcement UI with the Loadings, Comic Art with Battlehud Portraits Colour)
    auto count_packs = [&](std::vector<Found> v) { return build_packs(v).size(); };
    std::vector<uint64_t> big;
    for (uint64_t h = 1; h <= 300; ++h) big.push_back(h);
    check(count_packs({ F("x.zip/a", "name=A\n", { 1, 2, 3 }), F("y.zip/b", "name=B\n", { 3, 2, 1 }) }) == 1, "roots with the same files: gathered");
    check(count_packs({ F("x.zip/a", "name=A\n", { 1, 2 }), F("y.zip/b", "name=B\n", { 1 }) }) == 1, "2 files against 1 of them (Jaccard 1/2): gathered");
    check(count_packs({ F("x.zip/a", "name=A\n", big), F("y.zip/b", "name=B\n", { 1 }) }) == 2, "300 files against 1 of them: a pack each");
    check(count_packs({ F("x.zip/a", "name=A\n", { 1, 2, 3, 4 }), F("y.zip/b", "name=B\n", { 3, 4, 5, 6, 7 }) }) == 2, "a partial overlap (2 of 7): a pack each");
    notes.clear();
    const std::vector<Found> cross = {
        F("Comic.rar/Comic", "name=Comic Art\nDummyMod=True\n", {}),
        F("Comic.rar/Hud", "name=BattleHud\nAddonFor=Comic Art\n", { 1, 2, 3 }),
        F("Comic.rar/Select", "name=Character Select\nAddonFor=Comic Art\n", { 10, 11, 12, 13 }),
        F("Hud.rar/Colour", "name=Battlehud Portraits Colour\n", { 1, 2, 3, 4, 5 }),
        F("Hud.rar/Customise", "name=Customise\nAddonFor=Battlehud Portraits Colour\nDummyMod=True\n", {}),
        F("Hud Ryu.rar/Ryu", "name=Ryu C1\nAddonFor=Customise\n", { 1 }),   // depth 2, deeper than Comic Art's BattleHud
    };
    const std::vector<Pack> cp = build_packs(cross, &notes);
    check(cp.size() == 2 && cp[0].name == "Battlehud Portraits Colour" && cp[1].name == "Comic Art" && cp[0].nodes.size() == 3,
          "packs whose trees share some files stay apart (an add-on archive under its own pack)");
    check(notes.size() == 1 && notes[0].find("both have 3 file(s)") != std::string::npos && notes[0].find("\"Comic Art\" wins") != std::string::npos,
          "the files two packs share: reported once per pair, the later by name wins them");
    if (cp.size() == 2) {
        const std::vector<Served> co = served_of(cp, cross);
        Choices ticks;
        ticks[cp[0].key] = { id(&cp[0], "Ryu C1"), id(&cp[0], "Battlehud Portraits Colour") };
        ticks[cp[1].key] = { id(&cp[1], "BattleHud") };
        const HashMap cw = winners(co, ticks);
        check(get(cw, 1) == copy_of(at(&cp[1], "BattleHud"), 1) && get(cw, 2) == copy_of(at(&cp[1], "BattleHud"), 2) &&
              get(cw, 4) == copy_of(at(&cp[0], "Battlehud Portraits Colour"), 4),
              "a file two packs have: the later pack's ticked option wins it (over a deeper one of the other), the rest stays");
    }

    Choices c = parse_settings_choices("\xEF\xBB\xBF{ \"title_pack\": \"t1\", \"nested\": {\"ui_choices\": {\"ux\": [\"no\"]}},\n"
                                       " \"ui_choices\": { \"U0123456789AB\": [\" N1 \", \"n2\", 3, \"n2\"], \"u2\": \"not a list\", \"u3\": [] },\n \"skip_intro\": true }");
    check(c.size() == 2 && c["u0123456789ab"] == std::vector<std::string>{ "n1", "n2" } && c.count("u3") && c["u3"].empty() && !c.count("ux") && !c.count("u2"),
          "settings.json's ui_choices: top level only, any case, spaces, numbers and other values skipped");
    check(parse_settings_choices("{\"select_options_key\": \"C\"}").empty() && parse_settings_choices("").empty() && parse_settings_choices("[1]").empty(),
          "no ui_choices, an empty file, not an object: nothing ticked");
    c = parse_settings_choices("{\"ui_choices\": {\"u1\": [\"n1\"], \"u2\": [\"n");
    check(c.count("u1") && c["u1"] == std::vector<std::string>{ "n1" } && (!c.count("u2") || c["u2"].empty()), "a text cut short keeps what came before");
    c = parse_choices(" {\"u1\": [\"n1\", \"n2\"], \"u2\": []} ");
    check(c.size() == 2 && c["u1"].size() == 2 && parse_choices("{}").empty() && parse_choices("null").empty(), "the ui_choices object itself (SF6UISlots_Apply)");

    const std::string js = registry_text(packs, applied(packs, launch), {});
    check(js.find("\"key\": \"" + fgk + "\", \"name\": \"FG Artwork\"") != std::string::npos &&
          js.find("\"kind\": \"title\", \"choice\": \"\"") != std::string::npos &&
          js.find("\"name\": \"Luke\", \"description\": \"\", \"kind\": \"option\", \"choice\": \"one\", \"group\": \"" + arcade->id + "\"") != std::string::npos &&
          js.find("\"name\": \"Default Set\", \"description\": \"\", \"kind\": \"option\", \"choice\": \"check\", \"group\": \"\", \"files\": 4") != std::string::npos &&
          js.find("\"applied\": { \"" + fgk + "\": [\"" + id(fg, "Default Set") + "\", \"" + id(fg, "Dark Reign") + "\"] }") != std::string::npos,
          "registry: packs, nodes (kind, choice, group, files), what is applied");
    check(registry_text({}, {}, {}) == "{\n  \"version\": 1,\n  \"packs\": [],\n  \"game_textures\": {},\n  \"applied\": {}\n}\n", "registry without packs");

    // fighters: the folder after character_image/, subset choices "<id>@<fid>"
    const std::string fp = "natives/stm/product/gui/data/character_image/013/battlehud/tex_battlehud_012_1p_iam.tex.241101895";
    check(fighter_of_path(fp) == "013", "fighter of a path: the folder decides, not the file name");
    check(fighter_of_path("NATIVES/STM/Product/GUI/Data/Character_Image/021/x.tex.1") == "021", "fighter of a path: any case");
    check(fighter_of_path("natives/stm/product/gui/data/character_image/ryu/x.tex.1").empty() &&
          fighter_of_path("natives/stm/product/gui/data/character_image//x.tex.1").empty(), "fighter of a path: a folder without digits or empty: none");
    check(fighter_of_path("natives/stm/product/gui/cmn/ui01900/x.tex.241101895").empty() &&
          fighter_of_path("natives/stm/streaming/product/gui/cmn/x.tex.241101895").empty(), "fighter of a path: no character_image, a streaming path: none");
    check(fighter_of_path("natives/stm/streaming/product/gui/data/character_image/005/x.tex.1") == "005", "fighter of a path: a streaming path under a fighter folder");

    auto G = [](const char* path, const char* ini, std::vector<uint64_t> files) {
        Found f;
        f.path = path;
        f.info = parse_modinfo(ini);
        f.files = std::move(files);
        return f;
    };
    const std::vector<Found> fin = { G("H.zip/Root", "name=Hud\nDummyMod=True\n", {}), G("H.zip/Colour", "name=Colour\nAddonFor=Hud\n", { 11, 12, 13 }) };
    std::vector<Pack> fpacks = build_packs(fin);
    check(fpacks.size() == 1 && fpacks[0].nodes.size() == 2, "fighter packs: a title and a box");
    if (fpacks.size() == 1 && fpacks[0].nodes.size() == 2) {
        Pack& hp = fpacks[0];
        Node& title = hp.nodes[0];
        Node& box = hp.nodes[1];
        box.fids = { "013", "021" };
        box.fighters["013"] = { "product/gui/data/character_image/013/a.tex" };
        box.fighters["021"] = {};
        box.fighters_only = true;
        const std::string whole = box.id, s13 = subset_id(box.id, "013"), s21 = subset_id(box.id, "021");
        std::string w, fid;
        check(split_choice(s13, w, fid) && w == whole && fid == "013" && !split_choice(whole, w, fid) && w == whole && fid.empty(), "split a choice id");
        Choices ch;
        ch[hp.key] = { s21, s13, subset_id(box.id, "099"), subset_id(title.id, "013") };
        check(applied(fpacks, ch)[hp.key] == std::vector<std::string>{ s13, s21 }, "applied: subset ids kept in fid order, an unknown fid dropped, a title's dropped");
        ch[hp.key] = { s13, whole };
        check(applied(fpacks, ch)[hp.key] == std::vector<std::string>{ whole }, "applied: the whole id drops the same node's subset ids");

        // three files: 11 under 013, 12 under 021, 13 under no fighter; a second option (deeper) has 11 too
        Served a{ hp.key, whole, 1, 1, {}, 0, {} };
        a.files = { { 11, 1101 }, { 12, 1201 }, { 13, 1301 } };
        a.fid = { { 11, "013" }, { 12, "021" } };
        Served b{ hp.key, "nother", 2, 2, {}, 0, {} };
        b.files = { { 11, 2101 } };
        b.fid = { { 11, "013" } };
        const std::vector<Served> fo = { a, b };
        Choices sub;
        sub[hp.key] = { s21 };
        check(winners(fo, sub) == HashMap{ { 12, 1201 } }, "winners: a subset id serves only that fighter's files");
        sub[hp.key] = { s13 };
        check(winners(fo, sub) == HashMap{ { 11, 1101 } }, "winners: a subset id of the other fighter");
        sub[hp.key] = { s13, "nother" };
        check(winners(fo, sub) == HashMap{ { 11, 2101 } }, "winners: a deeper option ticked whole still wins a file the subset has");
        sub[hp.key] = { whole };
        check(winners(fo, sub).size() == 3, "winners: the whole id serves all its files");

        const std::map<std::string, std::string> gt = { { "product/gui/data/character_image/013/a.tex", "_uislots/game/product/gui/data/character_image/013/a.tex" } };
        const std::string rj = registry_text(fpacks, {}, gt);
        check(rj.find("\"fighters\": { \"013\": [\"product/gui/data/character_image/013/a.tex\"], \"021\": [] }, \"fighters_only\": true }") != std::string::npos &&
              rj.find("\"game_textures\": {\n    \"product/gui/data/character_image/013/a.tex\": \"_uislots/game/product/gui/data/character_image/013/a.tex\"\n  }") != std::string::npos &&
              registry_text(packs, applied(packs, launch), {}).find("\"fighters\"") == std::string::npos,
              "registry: fighters and fighters_only per node that has fighters, game_textures at the top");
    }
}

// The picture cache: the key changes with any input, a cache file round-trips and a damaged one is refused
// The battle HUDs told from packs of options (ui_slots.hpp: build_huds, hud_*), served whole by with_hud
void test_huds() {
    printf("battle HUDs:\n");
    using namespace ui_slots;
    const std::string es = "natives/stm/product/gui/es/ui30000/", im = "natives/stm/product/gui/data/character_image/";
    auto mod = [](const std::string& path, const std::string& name, const std::string& bundle, const std::vector<std::string>& files) {
        Found f;
        f.path = path;
        f.info.name = name;
        f.info.bundle = bundle;
        f.info.author = "Izal";
        for (auto& x : files) { f.files.push_back(pak_path_hash(std::string_view(x))); hud_look(f.hud, x); }
        return f;
    };
    const std::vector<std::string> sim = { es + "ui30010/ui30010_07.gui.1", es + "ui30011/ui30011_07.gui.1", es + "ui30013/ui30013_07.gui.1",
                                           "natives/stm/product/gui/es/ui30100/ui30102/battlehud_timer.pfb.17", im + "001/battlehud/tex_battlehud_001_1p_iam.tex.2" };
    std::vector<std::string> def = sim;
    def.push_back(es + "ui30010/battlehud_vitalgaugesingle.pfb.17");
    std::vector<Found> in = {
        mod("a.zip/1 Main", "CvS2 HUD Sim Sim 3.3 - Main HUD", "CvS2 HUD Sim Sim 3.3", sim),
        mod("a.zip/2 Super", "CvS2 HUD Sim Sim 3.3 - Super Meter", "CvS2 HUD Sim Sim 3.3", { es + "ui30012/ui30012_07.gui.1" }),
        mod("a.zip/3 Main red", "CvS2 HUD Sim Sim 3.3 - Main HUD red", "CvS2 HUD Sim Sim 3.3", sim),
        mod("tint", "Blue life bar", "", { es + "ui30010/tex_a.tex.2" }),
    };
    std::vector<std::string> notes;
    std::vector<Pack> p = build_all(in, &notes);
    check(p.size() == 2 && !p[0].hud && p[1].hud == 7 && p[1].name == "CvS2 HUD", "a HUD on Sim Sim's files, and a recolour that stays a pack of options");
    check(p.size() == 2 && p[1].nodes.size() == 2 && notes.size() == 1, "a variant of a part already in is left out, with a note");
    check(p.size() == 2 && p[0].nodes.size() == 1 && p[0].nodes[0].found == 3, "the other packs keep their own mods");
    const std::string key = p.size() == 2 ? p[1].key : "";
    std::vector<Found> next = { mod("b/1", "CvS2 HUD Sim Sim 3.4 - Main HUD", "CvS2 HUD Sim Sim 3.4", sim), mod("c.zip/1", "CvS2 HUD 3.4 - Main HUD", "CvS2 HUD 3.4", def) };
    p = build_all(next);
    check(p.size() == 2 && p[0].hud == 1 && p[1].hud == 7 && p[0].name == "CvS2 HUD" && p[1].name == "CvS2 HUD Sim Sim", "two of them: each its own name; the default HUD's life bars: base 1");
    check(p.size() == 2 && p[1].key == key && p[0].key != key, "the mod's next version keeps its key");
    const Choices on = with_hud(p, { { "u1", { "n1" } }, { p[0].key, { "x" } } }, key);
    check(on.size() == 2 && on.count("u1") && on.count(key) && on.at(key).size() == 1, "with_hud: the ticked options and the whole HUD, no other HUD");
    check(with_hud(p, {}, "").empty(), "with_hud: the game's own: nothing");
    check(hud_name("CvS2 HUD v3.3") == "CvS2 HUD" && hud_name("CvS2 HUD 3.3") == "CvS2 HUD" && hud_name("KOF 98") == "KOF 98", "a version at the end of the name goes");
    check(hud_short_name("Sim Sim HUD") == "Sim Sim HUD" && hud_short_name("SF4 Arcade HUD") == "Arcade HUD", "the game's HUD's name goes unless nothing is left");
    check(hud_face(im + "001/battlehud/tex_battlehud_001_2p_iam.tex.2") == "001_2" && hud_face(im + "001/battlehud/tex_x.tex.2").empty() && hud_face(im).empty(), "a portrait's fighter and side");
    std::vector<uint8_t> pfb(6, 0);
    for (int k = 0; k < 2; ++k) {
        for (char c : std::string("Product/GUI/data/HudVariant/Thumbnail/BattleHud_S_01_IM.tex")) { pfb.push_back(uint8_t(c)); pfb.push_back(0); }
        pfb.push_back(0); pfb.push_back(0);
    }
    const size_t size = pfb.size();
    const std::string pic = hud_pfb_patch(pfb, key, "hud");
    check(pic.size() == 59 && pfb.size() == size && pic.compare(0, 9, "_uislots/") == 0 && pfb[6] == '_' && pfb[6 + 60 * 2] == '_', "a prefab names our picture, twice, at the same length");
    std::vector<uint8_t> none(40, 1);
    check(hud_pfb_patch(none, key, "hud").empty(), "a prefab without a picture: none");
    const std::string an = "Product/GUI/es/ui30200/ui30201/parts/tex_round_IAM.tex", other = "Product/GUI/es/ui30200/ui30201/parts/tex_flare0_IM.tex";
    check(hud_kept("natives/stm/" + an + ".2") && hud_kept("natives/stm/product/gui/es/ui30200/ui30201/ui30201.gui.5") && !hud_kept(sim[0]) &&
          !hud_kept("natives/stm/product/gui/es/ui30200/ui30201/x.pfb.17"), "the announcements' screens and pictures, nothing else");
    std::vector<uint8_t> gui(4, 0);
    for (auto& t : { an, other, an }) { for (char c : t) { gui.push_back(uint8_t(c)); gui.push_back(0); } gui.push_back(0); gui.push_back(0); }
    const size_t gsize = gui.size();
    const std::string low = title_slots::detail::lower(an), own = hud_own(key, low);
    check(own.size() == an.size() && hud_screen_patch(gui, key, { low }) == 2 && gui.size() == gsize && gui[4] == '_' && gui[4 + (an.size() + 1) * 2] == 'P',
          "a screen names our copy of the pictures the mod has, at the same length, and the game's others");
    check(hud_own_entry(key, "natives/STM/" + an + ".241101895") == "natives/stm/" + own + ".241101895" &&
          hud_own_entry(key, "natives/stm/streaming/" + an + ".2") == "natives/stm/streaming/" + own + ".2" && hud_own_entry(key, "natives/stm/a/b.pfb.17").empty(),
          "the entry of our copy, its streamed half too");
    std::vector<uint8_t> two(8, 0);
    for (auto& t : { std::string("Product/GUI/es/ui30200/ui30201/parts/mt_round.mdf2"), other, std::string("Product/GUI/es/ui30200/ui30202/parts/uvs_fight.uvs") }) {
        for (char c : t) { two.push_back(uint8_t(c)); two.push_back(0); }
        two.push_back(0); two.push_back(0);
    }
    const std::vector<std::string> links = hud_screen_links(two);
    check(links.size() == 2 && links[0] == "product/gui/es/ui30200/ui30201/parts/mt_round.mdf2" && hud_own(key, links[1]).size() == links[1].size() && hud_is(hud_own(key, links[1]), ".uvs"),
          "the materials and sheets a screen names, and our path for them");
}

void test_pic_cache() {
    printf("Picture cache\n");
    using namespace pic_cache;
    const std::string k = key("ui", "ui_mods/A.zip/x/shot.png", 1000, 5000, 0, 0);
    check(k.size() == 16 && k == key("ui", "ui_mods/A.zip/x/shot.png", 1000, 5000, 0, 0), "cache key: 16 hex digits, the same inputs the same key");
    check(k == key("ui", "UI_MODS/a.zip/X/SHOT.png", 1000, 5000, 0, 0), "cache key: the path in any case");
    check(k != key("title", "ui_mods/A.zip/x/shot.png", 1000, 5000, 0, 0) && k != key("ui", "ui_mods/A.zip/x/shot2.png", 1000, 5000, 0, 0) &&
          k != key("ui", "ui_mods/A.zip/x/shot.png", 1001, 5000, 0, 0) && k != key("ui", "ui_mods/A.zip/x/shot.png", 1000, 5001, 0, 0) &&
          k != key("ui", "ui_mods/A.zip/x/shot.png", 1000, 5000, 64, 36) && key("t", "p", 1, 2, 64, 36) != key("t", "p", 1, 2, 36, 64),
          "cache key: another namespace, path, size, time or cell size, another key");
    Parts p;
    p.tex = { 1, 2, 3, 4, 5 };
    p.thumb = { 9, 8 };
    const std::vector<uint8_t> raw = pack(p);
    Parts q;
    check(unpack(raw, q) && q.tex == p.tex && q.thumb == p.thumb && q.cell.empty() && q.band.empty(), "cache file: written and read back");
    std::vector<uint8_t> cut(raw.begin(), raw.end() - 1), longer = raw, bad = raw;
    longer.push_back(0);
    bad[0] = 'X';
    Parts none;
    check(!unpack(cut, none) && !unpack(longer, none) && !unpack(bad, none) && !unpack({}, none) && !unpack(pack(Parts{}), none),
          "cache file: cut short, longer, wrong magic, empty or without a .tex: refused");
}

// A pack lacking a title file another background has gets the game's own copy of it on the switch (title_slots::fill_from_game)
void test_title_fill() {
    printf("Title switch: a pack that lacks a movie\n");
    using E = std::vector<std::pair<uint64_t, uint64_t>>;
    const E game = { { 1, 901 }, { 2, 902 }, { 3, 903 } };   // start, loop, end -> the game's own copies
    E start_only = { { 1, 101 } };
    check(title_slots::fill_from_game(start_only, game) == 2 && start_only == E{ { 1, 101 }, { 2, 902 }, { 3, 903 } },
          "title_start alone: its own start, the game's loop and end");
    E whole = { { 1, 201 }, { 2, 202 }, { 3, 203 } };
    check(title_slots::fill_from_game(whole, game) == 0 && whole == E{ { 1, 201 }, { 2, 202 }, { 3, 203 } }, "all three movies: nothing added");
    E loop_only = { { 2, 302 } };
    check(title_slots::fill_from_game(loop_only, game) == 2 && loop_only == E{ { 2, 302 }, { 1, 901 }, { 3, 903 } },
          "title_loop alone: its loop, the game's start and end");
    E none_held = { { 1, 101 } };
    check(title_slots::fill_from_game(none_held, {}) == 0 && none_held.size() == 1, "no game copy in the pak: nothing added");
    // with the title's sound banks (4 music, 5 narrator): the game's own of each, once a pack has them
    const E game_snd = { { 1, 901 }, { 2, 902 }, { 3, 903 }, { 4, 904 }, { 5, 905 } };
    E alpha3 = { { 1, 101 }, { 4, 104 }, { 5, 105 } };     // "Alpha 3 Alternative Intro": title_start, music, narrator
    check(title_slots::fill_from_game(alpha3, game_snd) == 2 && alpha3 == E{ { 1, 101 }, { 4, 104 }, { 5, 105 }, { 2, 902 }, { 3, 903 } },
          "start + banks: its own start and sounds, the game's loop and end");
    E silent = { { 1, 201 }, { 2, 202 }, { 3, 203 } };    // three movies, no bank
    check(title_slots::fill_from_game(silent, game_snd) == 2 && silent == E{ { 1, 201 }, { 2, 202 }, { 3, 203 }, { 4, 904 }, { 5, 905 } },
          "movies without banks: the game's music and narrator (not the launch pack's)");
}

// ---- Title sound banks (title_slots::check_title_bank): synthetic banks laid out as SF6's (version 135) ----
void put32(std::vector<uint8_t>& b, uint32_t v) { for (int k = 0; k < 4; ++k) b.push_back(uint8_t(v >> (8 * k))); }
void put_chunk(std::vector<uint8_t>& b, const char* tag, const std::vector<uint8_t>& data) {
    b.insert(b.end(), tag, tag + 4);
    put32(b, uint32_t(data.size()));
    b.insert(b.end(), data.begin(), data.end());
}
std::vector<uint8_t> bkhd(uint32_t version, uint32_t id) {
    std::vector<uint8_t> h;
    put32(h, version);
    put32(h, id);
    put32(h, 0);
    put32(h, 0);
    put32(h, 0);
    return h;
}
// A WEM of `size` bytes whose fmt chunk says `tag`
// tag 0xFFFE: a plain Microsoft WAV's WAVEFORMATEXTENSIBLE (40-byte fmt, 16-bit, 48 kHz, `field` at fmt +0x14, the PCM GUID) and a
// 4-byte JUNK chunk, as "Alpha 3" ships; tag 1: a 16-byte WAVEFORMATEX; other tags: an 18-byte fmt holding the tag alone
std::vector<uint8_t> wem(uint16_t tag, size_t size, uint16_t channels = 1, uint32_t field = 0x4) {
    std::vector<uint8_t> w = { 'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ' };
    auto p16 = [&](uint32_t v) { w.push_back(uint8_t(v)); w.push_back(uint8_t(v >> 8)); };
    if (tag == 0xFFFE || tag == 1) {
        put32(w, tag == 1 ? 16 : 40);
        p16(tag);
        p16(channels);
        put32(w, 48000);
        put32(w, 48000u * 2 * channels);
        p16(2 * channels);
        p16(16);
        if (tag == 0xFFFE) {
            p16(22);
            p16(16);
            put32(w, field);
            const uint8_t guid[16] = { 1, 0, 0, 0, 0, 0, 0x10, 0, 0x80, 0, 0, 0xAA, 0, 0x38, 0x9B, 0x71 };
            w.insert(w.end(), guid, guid + 16);
            w.insert(w.end(), { 'J', 'U', 'N', 'K', 4, 0, 0, 0, 0, 0, 0, 0 });
        }
    } else {
        put32(w, 18);
        p16(tag);
    }
    w.resize(std::max<size_t>(size, w.size() + 16), 0x5A);
    return w;
}
std::vector<uint8_t> media_bank(uint32_t id, const std::vector<std::pair<uint32_t, std::vector<uint8_t>>>& media) {
    std::vector<uint8_t> b, idx, data;
    put_chunk(b, "BKHD", bkhd(135, id));
    for (auto& [mid, w] : media) {
        while (data.size() % 16) data.push_back(0);
        put32(idx, mid);
        put32(idx, uint32_t(data.size()));
        put32(idx, uint32_t(w.size()));
        data.insert(data.end(), w.begin(), w.end());
    }
    put_chunk(b, "DIDX", idx);
    put_chunk(b, "DATA", data);
    return b;
}
struct SynthSound { uint32_t object, plugin; uint8_t stream; uint32_t media, size; };
std::vector<uint8_t> event_bank(uint32_t version, const std::vector<SynthSound>& sounds) {
    std::vector<uint8_t> b, h;
    put_chunk(b, "BKHD", bkhd(version, 77));
    put32(h, uint32_t(sounds.size() + 1));
    h.push_back(4);                       // an event first: skipped by its size
    put32(h, 9);
    put32(h, 1234);
    put32(h, 1);
    h.push_back(0);
    for (auto& s : sounds) {
        h.push_back(2);
        put32(h, 48);
        put32(h, s.object);
        put32(h, s.plugin);
        h.push_back(s.stream);
        put32(h, s.media);
        put32(h, s.size);
        h.push_back(0x11);                // uSourceBits
        for (int k = 0; k < 48 - 18; ++k) h.push_back(uint8_t(0xC0 + k));   // the node's other parameters
    }
    put_chunk(b, "HIRC", h);
    return b;
}

// A real plain WAV (16-bit, WAVE_FORMAT_EXTENSIBLE for more than 2 channels as a WAV editor writes it): `frames` of a sine per channel
std::vector<uint8_t> real_wav(uint16_t channels, uint32_t frames) {
    std::vector<uint8_t> d;
    for (uint32_t i = 0; i < frames; ++i)
        for (uint16_t c = 0; c < channels; ++c) {
            const int16_t v = int16_t(8000.0 * sin(6.2831853 * (220.0 * (c + 1)) * i / 48000.0));
            d.push_back(uint8_t(v)); d.push_back(uint8_t(uint16_t(v) >> 8));
        }
    std::vector<uint8_t> w = { 'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ' };
    auto p16 = [&](uint32_t v) { w.push_back(uint8_t(v)); w.push_back(uint8_t(v >> 8)); };
    const bool ext = channels > 2;
    put32(w, ext ? 40 : 16);
    p16(ext ? 0xFFFE : 1); p16(channels); put32(w, 48000); put32(w, 48000u * 2 * channels); p16(2 * channels); p16(16);
    if (ext) {
        p16(22); p16(16); put32(w, channels == 8 ? 0x63F : 0x3F);
        const uint8_t guid[16] = { 1, 0, 0, 0, 0, 0, 0x10, 0, 0x80, 0, 0, 0xAA, 0, 0x38, 0x9B, 0x71 };
        w.insert(w.end(), guid, guid + 16);
        w.insert(w.end(), { 'J', 'U', 'N', 'K', 4, 0, 0, 0, 0, 0, 0, 0 });
    }
    w.insert(w.end(), { 'd', 'a', 't', 'a' });
    put32(w, uint32_t(d.size()));
    w.insert(w.end(), d.begin(), d.end());
    const uint32_t body = uint32_t(w.size() - 8);
    memcpy(w.data() + 4, &body, 4);
    return w;
}

// Plain audio media converted to a Wwise media (title_audio, the "Alpha 3 Startup" case: a 7.1 WAV where the game plays Vorbis)
void test_title_audio() {
    printf("Title sounds: plain audio converted (title_audio)\n");
    using namespace title_slots;
    namespace ww = title_slots::wwise;
    const std::vector<uint8_t> vorbis = wem(0xFFFF, 200), music = wem(0xFFFF, 300);
    const std::vector<uint8_t> game_es = event_bank(135, { { 5, ww::kVorbis, 0, 100, 200 }, { 6, ww::kVorbis, 0, 200, 300 } });
    const std::vector<EventBank> events = { { "natives/stm/product/sound/wwise/ui_title_es.sbnk.1.x64", game_es, false } };
    const uint32_t frames = 4800;                                  // 0.1 s
    const std::vector<uint8_t> wav8 = real_wav(8, frames), wav1 = real_wav(1, frames);
    check(title_audio::plain_audio_kind(wav8.data(), wav8.size()) == "WAV" && title_audio::plain_audio_kind(wav1.data(), wav1.size()) == "WAV" &&
          title_audio::plain_audio_kind(vorbis.data(), vorbis.size()).empty(), "a WAV (extensible or not) is plain audio, a Wwise Vorbis media is not");
    title_audio::Pcm p;
    check(title_audio::decode(wav8.data(), wav8.size(), p, nullptr) && p.channels == 8 && p.rate == 48000 && p.frames() == frames,
          "an 8-channel WAV decoded: 8 channels, 48 kHz, every frame");
    {
        title_audio::Pcm d = p;
        title_audio::downmix_stereo(d);
        const int16_t* f = &p.s[100 * 8];
        const double want_l = f[0] + 0.70710678 * (f[2] + f[4] + f[6]), want_r = f[1] + 0.70710678 * (f[2] + f[5] + f[7]);
        check(d.channels == 2 && d.frames() == frames && std::abs(d.s[200] - want_l) <= 1 && std::abs(d.s[201] - want_r) <= 1,
              "7.1 mixed down to stereo: front + centre and surrounds at -3 dB, LFE left out");
    }
    const std::vector<uint8_t> pack = media_bank(11, { { 100, wav8 }, { 200, music } });
    check(check_title_bank(pack, events).refuse, "the pack's bank as it is: refused (PCM where the game plays Vorbis)");
    title_audio::Converted c = title_audio::convert_title_bank(pack, events, title_audio::Codec::Adpcm);
    std::vector<ww::Media> m;
    const size_t blocks = (frames + 63) / 64;
    check(c.ok && c.media == 1 && ww::media_of(c.bank, m) && m.size() == 2 && m[0].id == 100 && m[0].format == 0x0002 && m[0].channels == 2 &&
          m[1].id == 200 && m[1].size == 300, "converted to ADPCM: same ids, the plain media now Wwise ADPCM stereo, the game's media kept");
    check(m.size() == 2 && m[0].size == 8 + 4 + 8 + 24 + 8 + blocks * 0x24 * 2, "the ADPCM media: 0x24 bytes per channel per 64 frames");
    check(c.patches.size() == 1 && c.patches[0].plugin == title_audio::kPluginAdpcm && m.size() == 2 && c.patches[0].size == m[0].size,
          "the sound that plays it: codec ADPCM, its in-memory size");
    {
        std::vector<EventBank> patched = events;
        apply_sound_patches(patched[0].data, 0, c.patches);
        const BankVerdict again = check_title_bank(c.bank, patched);
        check(!again.refuse && again.patches.empty(), "the converted bank against the patched event bank: plays as it is");
    }
    c = title_audio::convert_title_bank(pack, events, title_audio::Codec::Pcm);
    check(c.ok && ww::media_of(c.bank, m) && m[0].format == 0xFFFE && m[0].fmt_len == 24 && m[0].size == 8 + 4 + 8 + 24 + 8 + frames * 4 &&
          c.patches.size() == 1 && c.patches[0].plugin == title_audio::kPluginPcm, "PCM as the option: Wwise's 0x18-byte fmt, 16-bit stereo");
    if (c.ok) {
        std::vector<ww::Chunk> cs;
        ww::chunks(c.bank, cs);
        const ww::Chunk* data = ww::chunk(cs, "DATA");
        check(data && title_audio::plain_audio_kind(c.bank.data() + data->data, m[0].size).empty(), "a Wwise PCM media is not plain audio (never converted twice)");
    }
    c = title_audio::convert_title_bank(media_bank(11, { { 100, wem(0xFFFF, 450) } }), events, title_audio::Codec::Adpcm);
    check(!c.ok && c.why.empty(), "a Vorbis media of another size: nothing plain to convert (refused as before)");
    c = title_audio::convert_title_bank(media_bank(11, { { 100, wav1 }, { 200, wem(0xFFFF, 333) } }), events, title_audio::Codec::Adpcm);
    check(!c.ok && !c.why.empty(), "plain audio beside a Wwise media its sound cannot play: not converted, said why");
    c = title_audio::convert_title_bank(media_bank(11, { { 300, wav1 } }), events, title_audio::Codec::Adpcm);
    check(!c.ok, "plain audio no sound plays: not converted");
}

// ---- VFX mods (vfx_mods.hpp): key, paths, private roots, rewrite, shapes, the private chain built from a fake game ----
std::vector<uint8_t> u16(const std::string& s) { std::vector<uint8_t> o; for (char c : s) { o.push_back(uint8_t(c)); o.push_back(0); } o.push_back(0); o.push_back(0); return o; }
std::vector<uint8_t> cat(std::initializer_list<std::vector<uint8_t>> parts) { std::vector<uint8_t> o; for (auto& p : parts) o.insert(o.end(), p.begin(), p.end()); return o; }
// A .user as the game writes one: USR header, RSZ block with one (type hash, crc) per instance (index 0 null), then the references
std::vector<uint8_t> usr(const std::vector<std::string>& types, const std::vector<std::string>& refs) {
    std::vector<uint8_t> d(96 + 8 * (types.size() + 1), 0);
    auto w32 = [&](size_t o, uint32_t v) { memcpy(&d[o], &v, 4); };
    auto w64 = [&](size_t o, uint64_t v) { memcpy(&d[o], &v, 8); };
    memcpy(&d[0], "USR\0", 4);
    w64(32, 48);                                                         // dataOffset: the RSZ block
    memcpy(&d[48], "RSZ\0", 4);
    w32(52, 16); w32(56, 1); w32(60, uint32_t(types.size() + 1));
    w64(48 + 24, 48);                                                    // instanceOffset (from the RSZ block)
    for (size_t i = 0; i < types.size(); ++i) { w32(96 + 8 * (i + 1), vfx_mods::type_hash(types[i])); w32(96 + 8 * (i + 1) + 4, 0x1234); }
    for (auto& r : refs) { auto x = u16(r); d.insert(d.end(), x.begin(), x.end()); }
    return d;
}
void test_vfx_mods() {
    printf("VFX mods: key, paths, private roots, rewrite, shapes, private chain (vfx_mods)\n");
    const std::string vk = vfx_mods::vfx_key("Mai/Mai PURPLE.zip", 28);
    check(vk.size() == 13 && vk[0] == 'x' && vk == vfx_mods::vfx_key("mai\\mai purple.zip", 28) && vk != vfx_mods::vfx_key("Mai/Mai PURPLE.zip", 27) &&
              vk != vfx_mods::vfx_key("Mai/Mai PURPLE.zip", 0) && vk.find_first_not_of("0123456789abcdef", 1) == std::string::npos &&
              vk.substr(1) == sound_mods::voice_key("Mai/Mai PURPLE.zip", 28).substr(1),
          "a slot's key: x + 12 hex digits, the voice key's method; the common slot (0) has its own");
    // paths
    check(vfx_mods::is_vfx_path("NATIVES\\STM\\PRODUCT\\VFX\\Resource\\Texture\\a.tex.241101895") && vfx_mods::is_vfx_path("natives/stm/product/vfx/character/cmn/x") &&
              !vfx_mods::is_vfx_path("natives/stm/product/model/x"), "a VFX path: anything under natives/stm/product/vfx/");
    check(vfx_mods::fighter_folder("natives/stm/Product/VFX/Character/FGM/esf028/EffectEditor/a.efx.3474371") == 28 &&
              vfx_mods::fighter_folder("natives/stm/product/vfx/character/cmn/a.efx.3474371") == 0 &&
              vfx_mods::fighter_folder("natives/stm/product/vfx/character/fgm/esf02/a") == 0 && vfx_mods::fighter_folder("natives/stm/product/model/a") == -1,
          "fighter folder: esfNNN under character/fgm/, else 0, -1 outside VFX");
    std::string ver;
    check(vfx_mods::ref_of("Natives/STM/Product/VFX/Resource/Texture/TEX_a/b.tex.241101895", &ver) == "product/vfx/resource/texture/tex_a/b.tex" &&
              ver == "241101895" && vfx_mods::ref_of("natives/stm/product/vfx/a.tex").empty() && vfx_mods::ref_of("natives/stm/product/vfx/a.tex.12x").empty() &&
              vfx_mods::game_version("product/vfx/a/b.mdf2") == "31" && vfx_mods::game_version("product/vfx/a/b.ucurve") == "53" &&
              vfx_mods::game_version("product/vfx/a/b.mmtr").empty() && vfx_mods::natives_of("Product/VFX/A.efx", "3474371") == "natives/stm/product/vfx/a.efx.3474371",
          "references: natives path <-> reference + version; the version the game reads per kind");
    check(vfx_mods::kind_of("product/vfx/character/fgm/esf028/effecteditor/a.efx") == vfx_mods::kFighterEfx &&
              vfx_mods::kind_of("product/vfx/character/cmn/effectprovider/a.user") == vfx_mods::kOtherContainer &&
              vfx_mods::kind_of("product/vfx/character/rzv/curve/a.ucurve") == vfx_mods::kCurve && vfx_mods::kind_of("product/vfx/a.vsdf") == vfx_mods::kOther,
          "kinds: by folder (a fighter's or not) and extension");
    // private roots: same length; the fixed ones; any other folder its own code; too short: none
    const std::string K = "x0123456789ab";
    std::string pr;
    auto priv = [&](const std::string& r) { std::string o; return vfx_mods::private_ref(r, K, o) ? o : std::string("-"); };
    check(priv("Product/VFX/Character/FGM/esf028/EffectEditor/efd_a.efx") == "_vfxslots/" + K + "/c/esf028/EffectEditor/efd_a.efx" &&
              priv("Product/VFX/Character/CMN/EffectProvider/epv_cmn_000_00.user") == "_vfxslots/" + K + "/m/EffectProvider/epv_cmn_000_00.user" &&
              priv("Product/VFX/Resource/Texture/TEX_10/a.tex") == "_vfxslots/" + K + "/rtex/TEX_10/a.tex" &&
              priv("Product/VFX/Resource/Material/mat/a.mdf2") == "_vfxslots/" + K + "/rmatl/mat/a.mdf2" &&
              priv("Product/VFX/Resource/Mesh/m/a.mesh") == "_vfxslots/" + K + "/h/m/a.mesh", "private roots: FGM c, CMN m, textures rtex, materials rmatl, meshes h");
    const std::string curve = "Product/VFX/Character/RZV/Curve/crv_a.ucurve", pc = priv(curve);
    check(pc.size() == curve.size() && pc.rfind("_vfxslots/" + K + "/", 0) == 0 && pc.substr(31) == "/crv_a.ucurve" &&
              pc.substr(24, 7).find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyz") == std::string::npos &&
              priv("product/vfx/character/rzv/curve/CRV_B.ucurve").substr(0, 32) == pc.substr(0, 32) &&
              priv("Product/VFX/Character/A2P/Curve/crv_a.ucurve").substr(24, 7) != pc.substr(24, 7),
          "private roots: another folder gets a code of its own length (7 digits for 32 characters), the same for the same folder");
    check(priv("Product/VFX/Ribbon.vsdf/x") == "-" && priv("Product/VFX/a.vsdf") == "-" && priv("Product/Model/a.mesh") == "-" &&
              !vfx_mods::private_ref("Product/VFX/Character/FGM/a.efx", "short", pr), "private roots: a folder shorter than 26 characters, another tree, a bad key: none");
    // the rewrite: same length, only the listed references, any case, the rest as written
    std::vector<uint8_t> d = cat({ { 1, 2, 3 }, u16("Product/VFX/Character/FGM/esf028/EffectEditor/efd_a.efx"), { 9 },
                                   u16("product/vfx/RESOURCE/texture/T/B.tex"), u16("Product/VFX/Character/FGM/esf028/EffectEditor/efd_a.efxx") });
    const size_t len = d.size();
    const auto refs = vfx_mods::refs_in(d);
    check(refs.size() == 3 && refs[0].at == 3 && refs[1].text == "product/vfx/RESOURCE/texture/T/B.tex", "references: every UTF-16 Product/VFX/ string, where it starts");
    check(vfx_mods::rewrite_refs(d, { "product/vfx/character/fgm/esf028/effecteditor/efd_a.efx", "product/vfx/resource/texture/t/b.tex" }, K) == 2 && d.size() == len &&
              d == cat({ { 1, 2, 3 }, u16("_vfxslots/" + K + "/c/esf028/EffectEditor/efd_a.efx"), { 9 }, u16("_vfxslots/" + K + "/rtex/T/B.tex"),
                         u16("Product/VFX/Character/FGM/esf028/EffectEditor/efd_a.efxx") }),
          "rewrite: the listed references (any case) to their private form, a longer name untouched, same length");
    // shapes: murmur3 of the type name, the RSZ instance census
    check(vfx_mods::type_hash("app.vfx.VfxDataContainer") == 0x6ad8909bu && vfx_mods::type_hash("via.Prefab") == 0xf53c28f9u &&
              vfx_mods::type_hash("app.vfx.VfxDataContainer.StandardDataSetting") == 0xc8d5fcb2u, "type hash: the game's (checked on epv_cmn_000_00.user)");
    check(vfx_mods::rsz_shape(usr({ "via.Prefab", "via.Prefab", "app.vfx.VfxDataContainer" }, {})) == "6ad8909b:1,f53c28f9:2" &&
              vfx_mods::rsz_shape({ 1, 2, 3 }).empty(), "shape: instances counted by type hash, hash order; not a .user: none");

    // a fake game. esf028's costume scene names C1 (a container), C2 (a container the mod changes), N (a .user that is no container).
    // The common scene (by its hash) names M1. C1 -> P1 -> E1 (changed) -> T1 (the game's), Product/VFX/s.mesh (the mod's, no private
    // form); C1 -> P2 -> E2 -> T2 (changed texture) + MAT1 -> T3 (changed texture); M1 -> PM -> EM (changed common efx) -> CRV (a curve
    // the mod adds in a new folder); C3 (named by no scene) -> P3 -> E3 (changed: unreached).
    const std::string F = "Product/VFX/Character/FGM/esf028/", CM = "Product/VFX/Character/CMN/";
    const std::string E1 = F + "EffectEditor/efd_1.efx", E2 = F + "EffectEditor/efd_2.efx", E3 = F + "EffectEditor/efd_3.efx", EM = CM + "EffectEditor/efd_m.efx";
    const std::string P1 = F + "EffectProvider/epvs_1.pfb", P2 = F + "EffectProvider/epvs_2.pfb", P3 = F + "EffectProvider/epvs_3.pfb", PM = CM + "EffectProvider/epvs_m.pfb";
    const std::string C1 = F + "EffectProvider/epv_esf028_c1.user", C2 = F + "EffectProvider/epv_esf028_style.user", C3 = F + "EffectProvider/epv_esf028_c3.user";
    const std::string N = F + "ebc_esf028.user", M1 = CM + "EffectProvider/epv_cmn_000_00.user";
    const std::string T1 = "Product/VFX/Resource/Texture/T/t1.tex", T2 = "Product/VFX/Resource/Texture/T/t2.tex", T3 = "Product/VFX/Resource/Texture/T/t3.tex";
    const std::string MAT1 = "Product/VFX/Resource/Material/M/mat1.mdf2", CRV = "Product/VFX/Character/RZV/Curve/crv_1.ucurve", SM = "Product/VFX/s.mesh";
    const std::vector<std::string> kCont = { "via.Prefab", "app.vfx.VfxDataContainer.StandardDataSetting", "app.vfx.VfxDataContainer" };
    std::map<std::string, std::vector<uint8_t>> game, mod;
    auto G = [&](const std::string& ref, std::vector<uint8_t> data) { game[vfx_mods::natives_of(ref, vfx_mods::game_version(ref))] = std::move(data); };
    auto M = [&](const std::string& ref, std::vector<uint8_t> data, const char* v = nullptr) {
        mod[vfx_mods::natives_of(ref, v ? v : vfx_mods::game_version(ref))] = std::move(data);
    };
    G("Product/CharParam/esf/esf028/esf028v00.scn", cat({ { 0, 1 }, u16(C1), u16(N), u16(C2), u16("Product/Model/esf/esf028/x.mesh") }));
    G(C1, usr(kCont, { P1, P2 }));
    G(C2, usr(kCont, { P1 }));
    G(C3, usr(kCont, { P3 }));
    G(N, usr({ "app.SomethingElse" }, { P1 }));
    G(M1, usr(kCont, { PM }));
    G(P1, cat({ { 7 }, u16(E1) }));
    G(P2, cat({ { 8 }, u16(E2) }));
    G(P3, cat({ { 9 }, u16(E3) }));
    G(PM, cat({ { 6 }, u16(EM) }));
    G(E1, cat({ { 1 }, u16(T1), u16(SM) }));
    G(E2, cat({ { 2 }, u16(T2), u16(MAT1) }));
    G(E3, { 3 });
    G(EM, cat({ { 4 }, u16(T1) }));
    G(MAT1, cat({ { 5 }, u16(T3) }));
    G(T1, { 10 }); G(T2, { 20 }); G(T3, { 30 }); G(SM, { 40 });
    const std::string common_scene = "natives/stm/common_scene";
    game[common_scene] = cat({ { 0 }, u16(M1), u16(CM + "ebc_cmn.user") });
    const vfx_mods::ReadFn rd = [&](const std::string& p, std::vector<uint8_t>& o) { auto it = game.find(p); if (it == game.end()) return false; o = it->second; return true; };
    const vfx_mods::ReadHashFn rdh = [&](uint64_t h, std::vector<uint8_t>& o) {
        if (h != vfx_mods::kCommonSceneHash || !game.count(common_scene)) return false;
        o = game[common_scene];
        return true;
    };
    M(E1, cat({ { 11 }, u16(T1), u16(SM) }));                                 // changed efx (names the game's T1 and the mod's mesh)
    M(SM, { 41 });                                                             // changed, its folder too short: stays the game's
    M(T2, { 21 }); M(T3, { 31 });                                              // changed textures (E2, MAT1 the game's)
    M(EM, cat({ { 44 }, u16(T1), u16(CRV) }));                                 // changed common efx naming a curve the mod adds
    M(CRV, { 50 });
    M(C2, usr({ "via.Prefab", "via.Prefab", "app.vfx.VfxDataContainer.StandardDataSetting", "app.vfx.VfxDataContainer" }, { P1 }));   // a graft
    M(E3, { 33 });                                                             // changed, reached by nothing
    M("Product/VFX/Resource/Texture/T/lone.tex", { 60 });                     // new, named by nothing
    M("Product/VFX/Resource/Texture/T/old.tex", { 70 }, "143230113");         // another version than the game reads
    M(T1, { 10 });                                                             // identical
    const vfx_mods::ModIndex idx = vfx_mods::index_mod(mod, rd);
    size_t st[4] = {};
    for (auto& f : idx.files) ++st[f.state];
    check(idx.files.size() == 11 && st[vfx_mods::kChanged] == 7 && st[vfx_mods::kAdded] == 2 && st[vfx_mods::kIdentical] == 1 &&
              st[vfx_mods::kOtherVersion] == 1 && idx.used.size() == 9, "mod index: 7 changed, 2 new, 1 identical, 1 other version");
    check(vfx_mods::slot_fighters(idx, rd) == std::vector<int>{ 28 }, "slots: the fighter whose folder the mod changes and who has a costume scene");
    vfx_mods::GameCache cache;
    const vfx_mods::Chain c = vfx_mods::build_chain(K, 28, idx, rd, rdh, &cache);
    std::map<std::string, std::vector<uint8_t>> got(c.files.begin(), c.files.end());
    auto at = [&](const std::string& ref) { std::string o; vfx_mods::private_ref(ref, K, o); return vfx_mods::natives_of(o, vfx_mods::game_version(ref)); };
    check(c.ok && c.scenes == 1 && c.roots == 2 && c.roots_common == 1 && c.left == 0, "chain: one scene, its 2 containers (not the .user that is none), 1 common");
    std::vector<std::string> games;
    for (auto& e : c.containers) games.push_back(e.substr(e.find('=') + 1));
    check(games == std::vector<std::string>{ C1, C2, M1 } && c.containers_mod == 1 && c.containers[2] == priv(M1) + "=" + M1,
          "chain: the containers in order (the fighter's, then the common one); the mod's graft is one");
    const std::string shC1 = vfx_mods::rsz_shape(game[vfx_mods::natives_of(C1, "2")]);
    check(c.shapes.size() == 3 && c.shapes[1] == vfx_mods::rsz_shape(mod[vfx_mods::natives_of(C2, "2")]) + "=" + vfx_mods::rsz_shape(game[vfx_mods::natives_of(C2, "2")]) &&
              c.shapes[0] == shC1 + "=" + shC1 && c.shapes[1] != c.shapes[0],
          "chain: each container's shapes, its copy's then the game's (the mod's graft: 2 prefabs against 1)");
    for (const std::string& r : { E1, P1, C1, C2, T2, T3, E2, MAT1, P2, EM, PM, M1, CRV })
        check(got.count(at(r)) == 1, ("chain: private copy of " + r).c_str());
    check(got.size() == 13 && !got.count(at(T1)) && !got.count(at(E3)) && !got.count(at(P3)) && !got.count(at(C3)) && !got.count(at(N)) && c.no_private_form == 1,
          "chain: 13 copies; the game's untouched texture, the unreached chain, the non-container not; the too-short mesh has no private form");
    std::vector<uint8_t> want = cat({ { 2 }, u16(priv(T2)), u16(priv(MAT1)) });
    check(got[at(E2)] == want && got[at(MAT1)] == cat({ { 5 }, u16(priv(T3)) }) && got[at(EM)] == cat({ { 44 }, u16(T1), u16(priv(CRV)) }) &&
              got[at(E1)] == cat({ { 11 }, u16(T1), u16(SM) }) && got[at(CRV)] == std::vector<uint8_t>{ 50 },
          "chain: the game's efx and material made private for a changed texture; the curve in a new folder named privately; the game's T1 and the "
          "mesh without a private form keep their path");
    check(c.kinds[vfx_mods::kTexture].changed == 2 && c.kinds[vfx_mods::kTexture].added == 1 && c.kinds[vfx_mods::kTexture].served == 2 &&
              c.kinds[vfx_mods::kTexture].other_version == 1 && c.kinds[vfx_mods::kFighterEfx].served == 1 && c.kinds[vfx_mods::kFighterEfx].game == 1 &&
              c.kinds[vfx_mods::kOtherEfx].served == 1 && c.kinds[vfx_mods::kCurve].served == 1 && c.kinds[vfx_mods::kMaterial].game == 1 &&
              c.kinds[vfx_mods::kFighterContainer].served == 1 && c.kinds[vfx_mods::kFighterContainer].game == 1,
          "chain: per kind, the mod's served and the game's made private");
    auto skipped = [&](const vfx_mods::Chain& x, const std::string& head) {
        return std::count_if(x.skipped.begin(), x.skipped.end(), [&](const std::string& s) { return s.rfind(head, 0) == 0; });
    };
    check(skipped(c, "product/vfx/character/fgm/esf028/effecteditor/efd_3.efx.3474371: changed") == 1 &&
              skipped(c, "product/vfx/resource/texture/t/lone.tex.241101895: new") == 1 && skipped(c, "product/vfx/resource/texture/t/old.tex.143230113") == 1 &&
              skipped(c, "product/vfx/s.mesh") == 1, "chain: the unreached, the other version and the folder too short are logged");
    // the cache: a second slot reads nothing again; materials are read only when the mod has a texture
    const size_t reads = cache.reads;
    vfx_mods::build_chain("x0000000000aa", 28, idx, rd, rdh, &cache);
    check(cache.reads == reads, "cache: a second slot of the pass reads no game file again");
    {
        std::map<std::string, std::vector<uint8_t>> m2;
        m2[vfx_mods::natives_of(E1, "3474371")] = { 99 };
        vfx_mods::GameCache c2;
        const vfx_mods::ModIndex i2 = vfx_mods::index_mod(m2, rd);
        const vfx_mods::Chain x = vfx_mods::build_chain(K, 28, i2, rd, rdh, &c2);
        check(x.ok && !c2.files.count("product/vfx/resource/material/m/mat1.mdf2") && x.containers.size() == 2,
              "no texture in the mod: the game's materials are not read; only the containers reaching the efx");
    }
    // a common slot: a mod with no fighter file (and one whose fighter folder has no costume scene)
    {
        std::map<std::string, std::vector<uint8_t>> m3;
        m3[vfx_mods::natives_of(EM, "3474371")] = { 45 };
        m3["natives/stm/product/vfx/character/fgm/esf101/effecteditor/x.efx.3474371"] = { 1 };
        const vfx_mods::ModIndex i3 = vfx_mods::index_mod(m3, rd);
        check(vfx_mods::slot_fighters(i3, rd) == std::vector<int>{ 0 }, "slots: no fighter with a costume scene: one common slot");
        const vfx_mods::Chain x = vfx_mods::build_chain(K, 0, i3, rd, rdh);
        check(x.ok && x.containers == std::vector<std::string>{ priv(M1) + "=" + M1 } && x.roots == 2 && x.scenes == 1 && x.files.size() == 3,
              "common slot: every fighter's containers are roots too; only the common chain reaches EM (M1, PM, EM)");
        vfx_mods::Slot sl;
        sl.key = K; sl.fighter = 0; sl.name = "Fire\tBlue"; sl.containers = x.containers; sl.shapes = x.shapes;
        check(vfx_mods::slots_text({ sl }) == K + "\t0\tFire Blue\t" + x.containers[0] + "\t" + x.shapes[0] + "\n",
              "the plugin's list: key, fighter (0 common), name, containers, shapes");
        game.erase(common_scene);
        const vfx_mods::Chain y = vfx_mods::build_chain(K, 0, i3, rd, rdh);
        check(!y.ok && skipped(y, "the game's common fighter scene") == 1, "no common scene: said, no common slot");
        game[common_scene] = cat({ { 0 }, u16(M1) });
    }
    {   // which way a picture of words reads: three letters L, 60 x 100, then the same picture mirrored
        const int W = 400, H = 200;
        std::vector<uint8_t> p(size_t(W) * H * 4, 0), q = p;
        for (int k = 0; k < 3; ++k)
            for (int y = 50; y < 150; ++y)
                for (int x = 0; x < 60; ++x)
                    if (x < 18 || y >= 135) memset(&p[(size_t(y) * W + 40 + k * 100 + x) * 4], 255, 4);
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) memcpy(&q[(size_t(y) * W + x) * 4], &p[(size_t(y) * W + W - 1 - x) * 4], 4);
        const double r = vfx_words::reading_score(p, W, H), l = vfx_words::reading_score(q, W, H);
        check(r > 1.5 && l < -1.5, "a picture of words: left to right above 0, backwards below");
        check(vfx_words::backwards_of({ 1.0, 0.9, -0.6, 0.0 }) == std::vector<bool>{ false, false, true, false }, "backwards: the negative among readable ones");
        check(vfx_words::backwards_of({ -1.0, -0.9, 0.6 }) == std::vector<bool>{ false, false, false }, "... none when most are negative (a font it cannot judge)");
    }
    {   // a texture of before 241101895 is the same file under another version: read as the game's own
        std::vector<uint8_t> t(64, 9), out;
        memcpy(t.data(), "TEX", 4);
        const uint32_t v = 143230113;
        memcpy(&t[4], &v, 4);
        std::string ver = "143230113";
        check(vfx_mods::convert_old_texture("a/b.tex", ver, t, out) && ver == "241101895" && out.size() == 64 && out[4] == 0x47 && out[5] == 0xEC && out[6] == 0x5E &&
                  out[7] == 0x0E && std::equal(out.begin() + 8, out.end(), t.begin() + 8), "an older texture: its version alone changes");
        std::string mdf = "143230113";
        check(!vfx_mods::convert_old_texture("a/b.mdf2", mdf, t, out) && mdf == "143230113", "... only a texture");
        std::map<std::string, std::vector<uint8_t>> m;
        const std::string N1 = "Product/VFX/Resource/Texture/T/word.tex";
        m[vfx_mods::natives_of(N1, "143230113")] = t;
        const vfx_mods::ModIndex i1 = vfx_mods::index_mod(m, rd);
        check(i1.files.size() == 1 && i1.files[0].state == vfx_mods::kAdded && i1.files[0].version == "241101895" && (*i1.files[0].data)[4] == 0x47, "mod index: an older texture is used");
        m[vfx_mods::natives_of(N1, "241101895")] = { 1, 2 };
        const vfx_mods::ModIndex i2 = vfx_mods::index_mod(m, rd);
        check(i2.files.size() == 1 && i2.files[0].data->size() == 2, "mod index: both versions: the game's version's file");
    }
    {   // a common effect a fighter's prefab names (the Drive effects): the common slot makes that fighter's containers private
        const std::string ED = CM + "EffectEditor/efd_10_drive_000_00.efx";
        G(ED, { 77 });
        G(P1, cat({ { 7 }, u16(E1), u16(ED) }));
        std::map<std::string, std::vector<uint8_t>> m5;
        m5[vfx_mods::natives_of(ED, "3474371")] = { 78 };
        const vfx_mods::ModIndex i5 = vfx_mods::index_mod(m5, rd);
        const vfx_mods::Chain x = vfx_mods::build_chain(K, 0, i5, rd, rdh);
        std::set<std::string> gs;
        for (auto& e : x.containers) gs.insert(e.substr(e.find('=') + 1));
        check(vfx_mods::slot_fighters(i5, rd) == std::vector<int>{ 0 } && x.ok && gs == std::set<std::string>{ C1, C2 } && x.kinds[vfx_mods::kOtherEfx].served == 1,
              "common slot: a common efx named by a fighter's prefab makes that fighter's containers private (C1, C2), not the common one");
        {   // that common mod with the fighter's own slot (his E1 changed): his prefab P1 names both slots' copies, his containers name it
            const std::string KF = "x00000000000f";
            std::map<std::string, std::vector<uint8_t>> m6;
            m6[vfx_mods::natives_of(E1, "3474371")] = { 79 };
            const vfx_mods::ModIndex i6 = vfx_mods::index_mod(m6, rd);
            const vfx_mods::Chain y = vfx_mods::build_chain(KF, 28, i6, rd, rdh);
            vfx_mods::MergePart fp, cp;
            fp.key = KF; fp.fighter = 28; fp.priv = y.priv; fp.namers = y.namers; fp.containers = y.containers; fp.shapes = y.shapes;
            cp.key = K; cp.priv = x.priv;
            std::vector<std::pair<std::string, std::vector<uint8_t>>> files;
            vfx_mods::Slot v;
            const bool ok = vfx_mods::merge_slots(fp, cp, files, v);
            auto in_slot = [](const std::string& ref, const std::string& key) { std::string o; vfx_mods::private_ref(ref, key, o); return o; };
            std::map<std::string, std::vector<uint8_t>> by(files.begin(), files.end());
            const std::string p1 = vfx_mods::natives_of(in_slot(P1, v.key), "17"), c1 = vfx_mods::natives_of(in_slot(C1, v.key), "2");
            check(ok && v.with_fighter == KF && v.with_common == K && v.key.size() == 13 && v.key != KF && v.key != K && files.size() == 3 && by.count(p1) && by.count(c1) &&
                      by[p1] == cat({ { 7 }, u16(in_slot(E1, KF)), u16(in_slot(ED, K)) }),
                  "merged slot: the fighter's prefab once more, naming his effect's copy and the common one's");
            check(v.containers.size() == 2 && v.containers[0] == in_slot(C1, v.key) + "=" + C1 && v.shapes == y.shapes && by[c1].size() == y.namers[0].second.size(),
                  "merged slot: his containers name that prefab, their shapes his slot's");
            check(vfx_mods::slots_text({ v }).empty() && vfx_mods::merged_text({ v }).rfind(v.key + "\t" + KF + "\t" + K + "\t", 0) == 0, "merged slot: in its own list only");
            cp.priv.clear();
            check(!vfx_mods::merge_slots(fp, cp, files, v), "merged slot: none when his prefabs name nothing of the common slot");
        }
        {   // a mod and the fighter's colour together: C1 -> P1, P2; C2 -> P1; P1 -> E1, ED. The mod: C2 with an effect of its own (EN) and the
            // picture T1 that E1 shows. The colour: E1, E2 nudged
            const std::string KM = "x0000000000a1", KC = "x0000000000c1", EN = F + "EffectEditor/efd_new.efx", PN = F + "EffectProvider/epvs_n.pfb";
            G(E1, cat({ { 50 }, u16(T1) }));
            G(E2, { 60 });
            G(P2, cat({ { 8 }, u16(E2), u16(ED) }));
            std::map<std::string, std::vector<uint8_t>> mm, mc;
            mm[vfx_mods::natives_of(C2, "2")] = usr(kCont, { P1, P2, PN });
            mm[vfx_mods::natives_of(PN, "17")] = cat({ { 9 }, u16(EN) });
            mm[vfx_mods::natives_of(EN, "3474371")] = { 90 };
            mm[vfx_mods::natives_of(T1, "241101895")] = { 91 };
            mc[vfx_mods::natives_of(E1, "3474371")] = cat({ { 51 }, u16(T1) });
            mc[vfx_mods::natives_of(E2, "3474371")] = { 61 };
            const vfx_mods::ModIndex im = vfx_mods::index_mod(mm, rd);
            vfx_mods::ModIndex ic = vfx_mods::index_mod(mc, rd);
            ic.common_stays = true;
            const vfx_mods::Chain hm = vfx_mods::build_chain(KM, 28, im, rd, rdh), hc = vfx_mods::build_chain(KC, 28, ic, rd, rdh);
            auto part_of = [](const std::string& key, const vfx_mods::Chain& h, bool leaves) {
                vfx_mods::MergePart p;
                p.key = key; p.fighter = 28; p.priv = h.priv; p.namers = h.namers; p.containers = h.containers; p.shapes = h.shapes; p.served = h.served;
                if (leaves) for (auto& [l, at] : h.copy_of) if (vfx_mods::kind_of(l) == vfx_mods::kFighterEfx) p.leaves[l] = h.files[at].second;
                return p;
            };
            const vfx_mods::MergePart pm = part_of(KM, hm, false), pc = part_of(KC, hc, true);
            std::vector<std::pair<std::string, std::vector<uint8_t>>> files;
            vfx_mods::Slot v;
            vfx_mods::MergePart both;
            const bool ok = vfx_mods::combine_slots(pm, pc, {}, files, v, both);
            auto in_slot = [](const std::string& ref, const std::string& key) { std::string o; vfx_mods::private_ref(ref, key, o); return o; };
            auto at = [&](const std::string& ref, const char* ver) { return vfx_mods::natives_of(in_slot(ref, v.key), ver); };
            std::map<std::string, std::vector<uint8_t>> by(files.begin(), files.end());
            check(ok && hm.ok && hc.ok && v.with_fighter == KM && v.with_common == KC && v.fighter == 28 && both.key == v.key, "a mod with a colour: one more slot");
            check(by[at(E1, "3474371")] == cat({ { 51 }, u16(in_slot(T1, KM)) }), "... the coloured effect that shows the mod's picture: once more, with that picture");
            check(!by.count(at(E2, "3474371")) && !by.count(at(EN, "3474371")) && !by.count(at(T1, "241101895")), "... an effect only one of them changes: its own copy serves");
            check(by[at(C2, "2")] == usr(kCont, { in_slot(P1, v.key), in_slot(P2, KC), in_slot(PN, KM) }) ||
                      by[at(C2, "2")] == usr(kCont, { in_slot(P1, v.key), in_slot(P2, v.key), in_slot(PN, KM) }),
                  "... the mod's container names the pair's, the colour's and the mod's prefabs");
            check(v.containers.size() == 2 && v.shapes.size() == 2 && by.count(at(C1, "2")), "... both containers, with their shapes");
            std::string shape;
            for (size_t i = 0; i < v.containers.size(); ++i) if (v.containers[i].find("=" + C2) != std::string::npos) shape = v.shapes[i];
            check(!shape.empty() && shape.substr(0, shape.find('=')) == vfx_mods::rsz_shape(by[at(C2, "2")]), "... a container's shape is its copy's");
            vfx_mods::MergePart cp;
            cp.key = K; cp.priv = x.priv;
            vfx_mods::Slot w;
            std::vector<std::pair<std::string, std::vector<uint8_t>>> f2;
            check(vfx_mods::merge_slots(both, cp, f2, w) && w.with_fighter == v.key &&
                      std::any_of(f2.begin(), f2.end(), [&](auto& e) { return e.first == vfx_mods::natives_of(in_slot(P1, w.key), "17") &&
                                  e.second == cat({ { 7 }, u16(in_slot(E1, v.key)), u16(in_slot(ED, K)) }); }),
                  "... and with a common mod: the pair's prefab once more, naming the three");
            {   // P2 is the colour's alone, but it names the common ED and the mod's C2 names it: copied too, for the common mod to reach it
                std::set<std::string> cm;
                for (auto& [l, pr] : x.priv) cm.insert(l);
                std::vector<std::pair<std::string, std::vector<uint8_t>>> f3, f4;
                vfx_mods::Slot v3, w3;
                vfx_mods::MergePart b3;
                const bool ok3 = vfx_mods::combine_slots(pm, pc, cm, f3, v3, b3) && vfx_mods::merge_slots(b3, cp, f4, w3);
                std::map<std::string, std::vector<uint8_t>> by3(f4.begin(), f4.end());
                check(ok3 && by3[vfx_mods::natives_of(in_slot(P2, w3.key), "17")] == cat({ { 8 }, u16(in_slot(E2, KC)), u16(in_slot(ED, K)) }) &&
                          by3[vfx_mods::natives_of(in_slot(C2, w3.key), "2")] == usr(kCont, { in_slot(P1, w3.key), in_slot(P2, w3.key), in_slot(PN, KM) }),
                      "... a prefab of the colour's alone under the mod's container: the common mod reaches it");
            }
            vfx_mods::MergePart none = pm;
            none.priv.clear(); none.namers.clear(); none.containers.clear(); none.served.clear();
            check(!vfx_mods::combine_slots(none, pc, {}, files, v, both), "... nothing in both: no slot");
            G(E1, cat({ { 1 }, u16(T1), u16(SM) }));
            G(E2, cat({ { 2 }, u16(T2), u16(MAT1) }));
            G(P2, cat({ { 8 }, u16(E2) }));
        }
        G(P1, cat({ { 7 }, u16(E1) }));
    }
    {
        std::map<std::string, std::vector<uint8_t>> same;
        same[vfx_mods::natives_of(T1, "241101895")] = { 10 };
        const vfx_mods::ModIndex i4 = vfx_mods::index_mod(same, rd);
        check(vfx_mods::slot_fighters(i4, rd).empty() && !vfx_mods::build_chain(K, 28, i4, rd, rdh).ok, "nothing differs: no slot");
    }
    check(vfx_mods::container_pak_path(c.containers[0]) == at(C1), "a container's pak path: natives/stm/<private, lower case>.2");
    // a resource outside the VFX folder (20/12): an effect of the mod names a texture the mod adds under product/light/; one it adds that
    // nothing names; a costume file; a mod of such files alone
    {
        const std::string LC = "Product/Light/LocalCubeMap/mode/mode0101_00/mode0101_00_LC_s1.tex", PL = priv(LC);
        check(vfx_mods::is_resource_path("natives/stm/product/light/localcubemap/mode/a.tex.241101895") && !vfx_mods::is_resource_path("natives/stm/product/vfx/a.tex.1") &&
                  !vfx_mods::is_resource_path("natives/stm/product/light/a.user.2") && !vfx_mods::is_resource_path("natives/stm/common/a.tex.1") &&
                  PL.size() == LC.size() && PL.rfind("_vfxslots/" + K + "/", 0) == 0 && PL.substr(PL.rfind('/')) == "/mode0101_00_LC_s1.tex",
              "a resource outside Product/VFX/: its kinds, its private form (its folder's code)");
        check(vfx_mods::refs_in(cat({ u16(LC), u16("Product/CharParam/a.user"), u16(T1) })).size() == 2, "references outside Product/VFX/: resources only");
        std::map<std::string, std::vector<uint8_t>> m2;
        m2[vfx_mods::natives_of(E1, "3474371")] = cat({ { 11 }, u16(LC) });
        m2[vfx_mods::natives_of(LC, "241101895")] = { 90 };
        m2["natives/stm/product/light/localcubemap/mode/mode0101_00/lone.tex.241101895"] = { 91 };
        m2["natives/stm/product/model/esf/esf028/001/20/body.mdf2.31"] = { 92 };
        const vfx_mods::ModIndex i2 = vfx_mods::index_mod(m2, rd);
        check(vfx_mods::slot_fighters(i2, rd) == std::vector<int>{ 28 } && i2.used.size() == 4, "such a mod: its fighter's slot");
        const vfx_mods::Chain c2 = vfx_mods::build_chain(K, 28, i2, rd, rdh);
        std::map<std::string, std::vector<uint8_t>> g2(c2.files.begin(), c2.files.end());
        check(c2.ok && g2.count(at(LC)) && g2[at(LC)] == std::vector<uint8_t>{ 90 } && g2[at(E1)] == cat({ { 11 }, u16(PL) }) && c2.served.size() == 2 &&
                  c2.no_private_form == 0 && c2.left == 0, "the texture is served beside the effect, which names the copy; the other two are left out");
        m2.erase(vfx_mods::natives_of(E1, "3474371"));
        check(vfx_mods::slot_fighters(vfx_mods::index_mod(m2, rd), rd).empty(), "resources alone make no slot");
    }
    {   // a colour slot: a grey picture (T1) that a fighter's effect and a common one both show
        std::map<std::string, std::vector<uint8_t>> m3;
        m3[vfx_mods::natives_of(E1, "3474371")] = cat({ { 11 }, u16(T1) });
        m3[vfx_mods::natives_of(T1, "241101895")] = { 99 };
        vfx_mods::ModIndex i3 = vfx_mods::index_mod(m3, rd);
        auto holds = [&](const std::string& ref) {
            const vfx_mods::Chain x = vfx_mods::build_chain(K, 28, i3, rd, rdh);
            for (auto& f : x.files) if (f.first == at(ref)) return true;
            return false;
        };
        check(holds(E1) && holds(T1) && holds(EM), "a mod's picture: every effect that names it takes it, the common ones too");
        i3.common_stays = true;
        check(holds(E1) && holds(T1) && !holds(EM) && !holds(PM) && !holds(M1), "a colour slot's: the common effects stay the game's");
    }
    {   // the colour slots' reflection map in grey: a 2-image 8x4 BC6H file of one-colour blocks, 2 mips
        auto block = [](uint32_t r, uint32_t g, uint32_t b) {            // BC6H mode 11: two 10-bit end points, every index 0 = the first
            std::vector<uint8_t> o(16, 0);
            auto bits = [&](int at, uint32_t v, int n) { for (int i = 0; i < n; ++i) if (v >> i & 1) o[size_t(at + i) / 8] |= uint8_t(1 << ((at + i) % 8)); };
            bits(0, 3, 5); bits(5, r, 10); bits(15, g, 10); bits(25, b, 10); bits(35, r, 10); bits(45, g, 10); bits(55, b, 10);
            return o;
        };
        std::vector<uint8_t> t(40 + 4 * 16, 0);
        auto put = [&](size_t o, auto v) { memcpy(t.data() + o, &v, sizeof v); };
        memcpy(t.data(), "TEX", 4);
        put(4, uint32_t(241101895)); put(8, uint16_t(8)); put(10, uint16_t(4)); put(12, uint16_t(1)); t[14] = 2; t[15] = 2 << 4; put(16, uint32_t(95));
        const uint32_t col[2][3] = { { 480, 0, 480 }, { 0, 480, 0 } };   // violet, green
        for (int i = 0; i < 2; ++i)
            for (int k = 0; k < 2; ++k) {
                const size_t e = 40 + (i * 2 + k) * 16;
                put(e, uint64_t(t.size())); put(e + 8, uint32_t(256)); put(e + 12, uint32_t(256));
                std::vector<uint8_t> row;
                for (int b = 0; b < (k ? 1 : 2); ++b) { auto x = block(col[i][0], col[i][1], col[i][2]); row.insert(row.end(), x.begin(), x.end()); }
                row.resize(256);
                t.insert(t.end(), row.begin(), row.end());
            }
        std::vector<uint8_t> g;
        std::string err;
        const bool ok = make_grey_map_tex(t, g, err);
        auto half = [&](size_t o) { uint16_t v; memcpy(&v, &g[o], 2); const int e = v >> 10 & 31, m = v & 1023; return e ? std::ldexp(double(m + 1024), e - 25) : std::ldexp(double(m), -24); };
        bool grey = ok && g.size() == 104 + 2 * (256 * 4 + 256 * 2) && g[14] == 2 && g[15] == 32 && g[16] == 10;
        double lum[2] = {};
        for (int i = 0; grey && i < 2; ++i)
            for (int k = 0; k < 2; ++k) {
                uint64_t off; memcpy(&off, &g[40 + (i * 2 + k) * 16], 8);
                for (int y = 0; y < (k ? 2 : 4); ++y)
                    for (int x = 0; x < (k ? 4 : 8); ++x) {
                        const size_t o = size_t(off) + y * 256 + x * 8;
                        grey = grey && half(o) == half(o + 2) && half(o) == half(o + 4) && half(o + 6) == 1.0 && (lum[i] == 0 || half(o) == lum[i]);
                        lum[i] = half(o);
                    }
            }
        check(grey && lum[0] > 0 && lum[1] > 0 && std::abs(lum[0] / lum[1] - (0.2126 + 0.0722) / 0.7152) < 0.002, "reflection map: every texel its luminance, faces and mips in place");
        t[16] = 71;
        check(!make_grey_map_tex(t, g, err) && g.empty() && !make_grey_map_tex({ 1, 2 }, g, err), "reflection map: another format or no texture: refused");
    }
    {   // a picture of light that holds a hue: BC7, 8 x 4, one mip: a blue block fading to nothing, then one whose transparency falls
        auto block = [](const int c[8]) {                           // mode 6, the components' two ends on 7 bits, index = the texel's
            std::vector<uint8_t> b(16);
            int at = 0;
            auto put = [&](uint32_t x, int n) { for (int i = 0; i < n; ++i, ++at) if (x >> i & 1) b[at / 8] |= uint8_t(1 << (at % 8)); };
            put(1u << 6, 7);
            for (int i = 0; i < 8; ++i) put(uint32_t(c[i]), 7);
            put(0, 1); put(0, 1);
            for (int i = 0; i < 16; ++i) put(uint32_t(i), i ? 4 : 3);
            return b;
        };
        const int blue[8] = { 2, 46, 3, 90, 4, 127, 127, 127 }, fade[8] = { 0, 20, 0, 60, 10, 120, 100, 0 };
        std::vector<uint8_t> t(56);
        memcpy(&t[0], "TEX\0", 4);
        const uint16_t w = 8, h = 4; memcpy(&t[8], &w, 2); memcpy(&t[10], &h, 2);
        t[12] = 1; t[14] = 1; t[15] = 16; t[16] = 99;
        const uint64_t off = 56; const uint32_t pitch = 32, size = 32;
        memcpy(&t[40], &off, 8); memcpy(&t[48], &pitch, 4); memcpy(&t[52], &size, 4);
        for (const int* c : { blue, fade }) { const auto b = block(c); t.insert(t.end(), b.begin(), b.end()); }
        std::vector<uint8_t> g, a, b;
        std::string err;
        int dw = 0, dh = 0;
        bool ok = make_grey_light_tex(t, g, err) && g.size() == t.size() && memcmp(g.data(), t.data(), 56) == 0 &&
                  decode_game_tex_rgba(t, a, dw, dh, err) && decode_game_tex_rgba(g, b, dw, dh, err) && dw == 8 && dh == 4;
        int off_by = 0, grey_by = 0, alpha_by = 0;
        for (size_t i = 0; ok && i < a.size(); i += 4) {
            grey_by = (std::max)({ grey_by, std::abs(b[i] - b[i + 1]), std::abs(b[i] - b[i + 2]) });
            off_by = (std::max)(off_by, std::abs(b[i] - (std::max)({ a[i], a[i + 1], a[i + 2] })));
            alpha_by = (std::max)(alpha_by, std::abs(b[i + 3] - a[i + 3]));
        }
        check(ok && grey_by == 0 && off_by <= 3 && alpha_by <= 3, "picture of light: each texel its brightest component, its transparency kept, same size and header");
        t[16] = 71;
        check(!make_grey_light_tex(t, g, err) && g.empty(), "picture of light: another format: refused");
        t[16] = 99; t.resize(80);
        check(!make_grey_light_tex(t, g, err) && g.empty(), "picture of light: a mip that is not in the file: refused");
    }
}

// ---- Sound mods (sound_mods.hpp): a voice mod's media bank merged into the game's, the game's event bank patched ----
// A Wwise Vorbis media as the game's: an 18-byte fmt with the tag and the channel count, filler after
std::vector<uint8_t> voice_wem(size_t size, uint16_t channels) {
    std::vector<uint8_t> w = { 'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 18, 0, 0, 0, 0xFF, 0xFF };
    w.push_back(uint8_t(channels)); w.push_back(uint8_t(channels >> 8));
    put32(w, 48000);
    w.resize(std::max<size_t>(size, w.size() + 16), 0x5A);
    return w;
}
void test_sound_mods() {
    printf("Sound mods: names, a voice bank merged into the game's (sound_mods)\n");
    namespace ww = title_slots::wwise;
    sound_mods::BankName bn;
    check(sound_mods::bank_name("natives/stm/product/sound/wwise/esf026_v_charaselect_m_jpn.sbnk.1.x64", bn) && bn.media && !bn.event &&
          bn.fighter == 26 && bn.group == "esf026_v_charaselect" && bn.lang == "jpn", "a media bank's name: fighter, group, language");
    check(sound_mods::event_bank_of("Natives\\STM\\Product\\Sound\\Wwise\\ESF026_V_M_ENG.sbnk.1.x64") == "natives/stm/product/sound/wwise/esf026_v_es.sbnk.1.x64",
          "its event bank: the same folder, <group>_es, the same version suffix (any case, any slash)");
    check(sound_mods::bank_name("natives/stm/product/sound/wwise/esf026_v_es.sbnk.1.x64", bn) && bn.event && !bn.media && bn.fighter == 26 &&
          bn.group == "esf026_v", "an event bank's name");
    check(!sound_mods::bank_name("natives/stm/product/sound/resource/snd_cnt_esf102_v_jpn.user.2", bn) &&
          sound_mods::event_bank_of("natives/stm/product/sound/wwise/esf026_v_es.sbnk.1.x64").empty(), "not a media bank: no event bank");
    check(sound_mods::bank_name("natives/stm/product/sound/wwise/ui_title_m_jpn.sbnk.1.x64", bn) && bn.media && bn.fighter == -1,
          "a bank that is no fighter's: fighter -1");
    check(sound_mods::is_sound_path("natives/stm/product/sound/wwise/a.sbnk.1.x64") && sound_mods::is_sound_path("NATIVES/STM/STREAMING/PRODUCT/SOUND/x.spck.1.x64") &&
          !sound_mods::is_sound_path("natives/stm/product/model/esf/esf026/x.mesh") && !sound_mods::is_sound_path("natives/stm/product/soundx/a"),
          "sound paths: product/sound or streaming/product/sound only");
    check(sound_mods::fighter_of("natives/stm/product/sound/wwise/esf026_v_m_jpn.sbnk.1.x64") == 26 &&
          sound_mods::fighter_of("natives/stm/product/sound/wwise/se_cmn_m.sbnk.1.x64") == -1, "a sound path's fighter");

    // Voice slots: which banks are a fighter's voice, where a slot's copies go, its key, the plugin's list, the served map
    auto voice = [&](const char* p) { sound_mods::BankName b; return sound_mods::bank_name(p, b) && sound_mods::is_voice_bank(b); };
    check(voice("natives/stm/product/sound/wwise/esf026_v_m_jpn.sbnk.1.x64") && voice("natives/stm/product/sound/wwise/esf026_v_es.sbnk.1.x64") &&
          voice("natives/stm/product/sound/wwise/esf026_v_charaselect_m_jpn.sbnk.1.x64") &&
          voice("natives/stm/product/sound/wwise/esf026_v_charaselect_es.sbnk.1.x64") &&
          !voice("natives/stm/product/sound/wwise/esf026_vx_m_jpn.sbnk.1.x64") && !voice("natives/stm/product/sound/wwise/esf026_se_m_jpn.sbnk.1.x64") &&
          !voice("natives/stm/product/sound/wwise/ui_title_m_jpn.sbnk.1.x64") && !voice("natives/stm/product/sound/resource/snd_esf026_v.user.2"),
          "a fighter's voice banks: esfNNN_v and esfNNN_v_<what>, media or event");
    check(sound_mods::private_voice_path("v0123456789ab", "Natives\\STM\\Product\\Sound\\Wwise\\ESF026_V_M_JPN.sbnk.1.x64") ==
              "natives/stm/_voiceslots/v0123456789ab/product/sound/wwise/esf026_v_m_jpn.sbnk.1.x64",
          "a slot's copy: natives/stm/_voiceslots/<key>/...");
    const std::string vk = sound_mods::voice_key("M. Bison/Wakamoto.rar/Bison Wakamoto", 26);
    check(vk.size() == 13 && vk[0] == 'v' && vk == sound_mods::voice_key("m. bison\\wakamoto.rar\\bison wakamoto", 26) &&
              vk != sound_mods::voice_key("M. Bison/Wakamoto.rar/Bison Wakamoto", 25) && vk != sound_mods::voice_key("M. Bison/Other.rar", 26),
          "a slot's key: v + 12 hex digits of its place (any case, any slash) and its fighter");
    {
        sound_mods::VoiceSlot a, b, c;
        a.key = "va"; a.fighter = 26; a.lang = "jpn"; a.name = "Wakamoto\tFinal"; a.files = { { 1, 11 }, { 2, 12 } };
        b.key = "vb"; b.fighter = 26; b.lang = "eng"; b.name = "Other"; b.files = { { 1, 21 } };
        c.key = "vc"; c.fighter = 1; c.lang = "jpn"; c.name = "Ryu"; c.files = { { 3, 31 } };
        const std::vector<sound_mods::VoiceSlot> all = { a, b, c };
        check(sound_mods::slots_text(all) == "va\t26\tjpn\tWakamoto Final\nvb\t26\teng\tOther\nvc\t1\tjpn\tRyu\n", "the plugin's list: one line per slot, no tab in a name");
        check(sound_mods::parse_keys(" VA, vc ,,\"vb\"") == std::vector<std::string>{ "va", "vc", "vb" } && sound_mods::parse_keys("").empty() &&
                  sound_mods::parse_keys(nullptr).empty(), "the chosen keys: comma-separated, any case");
        std::vector<std::string> what;
        auto served = sound_mods::serve(all, { "va", "vc", "vb", "nope" }, &what);
        std::sort(served.begin(), served.end());
        check(served == std::vector<std::pair<uint64_t, uint64_t>>{ { 1, 21 }, { 3, 31 } } && what.size() == 2,
              "served: one slot per fighter (the last named wins), unknown keys left out");
        check(sound_mods::serve(all, {}).empty(), "none chosen: nothing served");
    }

    // The game: lines 100, 200, 300 (Vorbis mono; 300 played streamed) and 400 of the other language, played by one event bank
    const uint32_t kId = 0x4AE25409;
    const std::vector<uint8_t> g100 = voice_wem(200, 1), g200 = voice_wem(300, 1), g300 = voice_wem(250, 1);
    const std::vector<uint8_t> game = media_bank(kId, { { 100, g100 }, { 200, g200 }, { 300, g300 } });
    const std::vector<uint8_t> es = event_bank(135, { { 1, ww::kVorbis, 0, 100, 200 }, { 2, ww::kVorbis, 0, 200, 300 }, { 3, ww::kVorbis, 2, 300, 250 },
                                                      { 4, ww::kVorbis, 0, 400, 500 } });
    // The mod (as 1844 ships it): 100 in Wwise PCM stereo, 200 in Vorbis of another size, 300 in Wwise PCM, 999 the game has not
    music_wem::Pcm pcm;
    pcm.rate = 48000;
    pcm.channels = 2;
    for (int i = 0; i < 4800; ++i) { pcm.s.push_back(int16_t(4000 * sin(i * 0.05))); pcm.s.push_back(int16_t(2000 * sin(i * 0.05))); }
    const std::vector<uint8_t> wpcm = music_wem::wem(pcm, music_wem::Codec::Pcm);
    const std::vector<uint8_t> mod = media_bank(kId, { { 999, voice_wem(90, 1) }, { 100, wpcm }, { 200, voice_wem(350, 1) }, { 300, wpcm } });
    sound_mods::Merged m = sound_mods::merge(game, mod, es);
    check(m.ok && m.game_media == 3 && m.mod_media == 4 && m.converted == 1 && m.resized == 1 && m.kept_streamed == 1 && m.unused == 1 && m.as_is == 0,
          "1844's case: a PCM line converted, a Vorbis line of another size resized, a streamed line kept, an unknown id left out");
    std::vector<ww::Media> lines;
    check(m.ok && ww::media_of(m.bank, lines) && lines.size() == 3 && lines[0].id == 100 && lines[1].id == 200 && lines[2].id == 300,
          "the merged bank: the game's ids in the game's order");
    check(lines.size() == 3 && lines[0].format == 0x0002 && lines[0].channels == 1 && lines[1].size == 350 && lines[2].size == 250,
          "line 100: ADPCM mixed down to the game's mono; 200: the mod's Vorbis; 300: the game's own");
    {
        std::vector<ww::Chunk> cs;
        check(ww::chunks(m.bank, cs) && cs.size() == 3 && cs[0].tag == "BKHD" && ww::rd32(m.bank, cs[0].data + 4) == kId, "the game's BKHD kept");
        const ww::Chunk* idx = ww::chunk(cs, "DIDX");
        bool aligned = idx != nullptr;
        for (size_t k = 0; idx && k < idx->size / 12; ++k) aligned &= ww::rd32(m.bank, idx->data + k * 12 + 4) % 16 == 0;
        check(aligned, "every line 16-aligned in DATA");
    }
    check(m.patches.size() == 2 && m.patches[0].plugin == ww::kAdpcm && lines.size() == 3 && m.patches[0].size == lines[0].size &&
          m.patches[1].plugin == ww::kVorbis && m.patches[1].size == 350, "two sounds to patch: 100 to ADPCM and its size, 200 its size");
    {
        title_slots::EventBank eb{ "esf026_v_es", es, false };
        check(title_slots::check_title_bank(m.bank, { eb }, {}, false, false).refuse, "against the game's event bank as it is: refused");
        title_slots::apply_sound_patches(eb.data, 0, m.patches);
        const title_slots::BankVerdict v = title_slots::check_title_bank(m.bank, { eb }, {}, false, false);
        check(!v.refuse && v.patches.empty(), "against the patched copy: every line plays as its sound says");
        std::vector<ww::Sound> snd;
        check(ww::sounds_of(eb.data, snd) && snd.size() == 4 && snd[2].plugin == ww::kVorbis && snd[2].size == 250 && snd[3].size == 500,
              "the streamed line's and the other language's sounds untouched");
        check(game.size() == media_bank(kId, { { 100, g100 }, { 200, g200 }, { 300, g300 } }).size() && es != eb.data, "the game's banks are copies");
    }
    // ADPCM and plain WAV lines
    m = sound_mods::merge(game, media_bank(kId, { { 100, music_wem::wem(pcm, music_wem::Codec::Adpcm) } }), es);
    check(m.ok && m.adpcm == 1 && m.patches.size() == 1 && m.patches[0].plugin == ww::kAdpcm, "a Wwise ADPCM line: as it is, its sound told ADPCM");
    m = sound_mods::merge(game, media_bank(kId, { { 200, real_wav(2, 4800) } }), es);
    check(m.ok && m.converted == 1 && ww::media_of(m.bank, lines) && lines[1].format == 0x0002 && lines[1].channels == 1,
          "a plain WAV line: converted to ADPCM, mono like the game's");
    m = sound_mods::merge(game, media_bank(kId, { { 100, g100 } }), es);
    check(m.ok && m.as_is == 1 && m.patches.empty() && m.bank == game, "the game's own line: the game's bank again, nothing patched");
    m = sound_mods::merge(game, media_bank(kId, { { 100, wem(0x0161, 400) } }), es);
    check(!m.ok && m.kept_unknown == 1 && !m.why.empty(), "a format not known here only: not used, said why");
    // Refused: another bank, another version, no line of the game's, not a bank
    check(!sound_mods::merge(game, media_bank(kId + 1, { { 100, wpcm } }), es).ok, "another bank id: refused");
    {
        std::vector<uint8_t> v134 = media_bank(kId, { { 100, wpcm } });
        v134[8] = 134;
        m = sound_mods::merge(game, v134, es);
        check(!m.ok && m.why.find("another version of the game") != std::string::npos, "another bank version: \"made for another version of the game\"");
    }
    check(!sound_mods::merge(game, media_bank(kId, { { 5, wpcm } }), es).ok, "no line of the game's: refused");
    check(!sound_mods::merge(game, { 1, 2, 3 }, es).ok && !sound_mods::merge(game, mod, { 1, 2, 3 }).ok, "not a bank, no event bank: refused");
}

// ---- A title movie's own audio track as the music (title_audio::movie_track, convert_title_bank with the track) ----
namespace tmv {
using Bytes = std::vector<uint8_t>;
void be16(Bytes& b, uint32_t v) { b.push_back(uint8_t(v >> 8)); b.push_back(uint8_t(v)); }
void be32(Bytes& b, uint32_t v) { for (int k = 3; k >= 0; --k) b.push_back(uint8_t(v >> (8 * k))); }
Bytes box(const char* type, const Bytes& body) {
    Bytes b;
    be32(b, uint32_t(body.size() + 8));
    b.insert(b.end(), type, type + 4);
    b.insert(b.end(), body.begin(), body.end());
    return b;
}
Bytes cat(std::initializer_list<Bytes> parts) { Bytes b; for (auto& p : parts) b.insert(b.end(), p.begin(), p.end()); return b; }
Bytes full(const Bytes& rest) { Bytes b = { 0, 0, 0, 0 }; b.insert(b.end(), rest.begin(), rest.end()); return b; }
Bytes hdlr(const char* kind) { Bytes b = { 0, 0, 0, 0, 0, 0, 0, 0 }; b.insert(b.end(), kind, kind + 4); b.resize(b.size() + 13, 0); return box("hdlr", b); }
// QuickTime SoundDescription v2 (lpcm): rate, channels, bits, flags (1 float, 2 big-endian, 4 signed, 8 packed)
Bytes lpcm_entry(double rate, uint32_t ch, uint32_t bits, uint32_t flags) {
    Bytes e = { 0, 0, 0, 0, 0, 0, 0, 1 };
    be16(e, 2); be16(e, 0); be32(e, 0);
    be16(e, 3); be16(e, 16); be16(e, 0xFFFE); be16(e, 0); be32(e, 0x10000); be32(e, 72);
    uint64_t u; memcpy(&u, &rate, 8); be32(e, uint32_t(u >> 32)); be32(e, uint32_t(u));
    be32(e, ch); be32(e, 0x7F000000); be32(e, bits); be32(e, flags); be32(e, ch * bits / 8); be32(e, 1);
    return box("lpcm", e);
}
// QuickTime SoundDescription v0 / v1 (sowt, twos, in24, ...), children (an enda box) after it
Bytes qt_entry(const char* fourcc, uint16_t version, uint16_t ch, uint16_t bits, uint32_t rate, uint32_t bytes_per_sample, const Bytes& children) {
    Bytes e = { 0, 0, 0, 0, 0, 0, 0, 1 };
    be16(e, version); be16(e, 0); be32(e, 0);
    be16(e, ch); be16(e, bits); be16(e, 0); be16(e, 0); be32(e, rate << 16);
    if (version == 1) { be32(e, 1); be32(e, bytes_per_sample * ch); be32(e, bytes_per_sample * ch); be32(e, bytes_per_sample); }
    e.insert(e.end(), children.begin(), children.end());
    return box(fourcc, e);
}
// A movie (ftyp, mdat, moov) whose sound track's chunks are `chunks` (frames per chunk) of `data` (frame bytes, interleaved);
// a video track first when `video`; stsc in runs, stsz constant (frame size, or 1 as old QuickTime writes it)
Bytes movie(const Bytes& entry, const Bytes& data, uint32_t frame, const std::vector<uint32_t>& chunks, bool video, bool legacy_size = false) {
    const Bytes ftyp = box("ftyp", { 'q', 't', ' ', ' ', 0, 0, 2, 0, 'q', 't', ' ', ' ' });
    const Bytes mdat = box("mdat", data);
    const uint32_t data_at = uint32_t(ftyp.size() + 8);
    Bytes stsc_b = full({}), stco_b = full({});
    std::vector<std::pair<uint32_t, uint32_t>> runs;
    for (size_t c = 0; c < chunks.size(); ++c)
        if (runs.empty() || runs.back().second != chunks[c]) runs.push_back({ uint32_t(c + 1), chunks[c] });
    be32(stsc_b, uint32_t(runs.size()));
    for (auto& [first, n] : runs) { be32(stsc_b, first); be32(stsc_b, n); be32(stsc_b, 1); }
    be32(stco_b, uint32_t(chunks.size()));
    uint32_t at = data_at, total = 0;
    for (uint32_t n : chunks) { be32(stco_b, at); at += n * frame; total += n; }
    Bytes stsz_b = full({});
    be32(stsz_b, legacy_size ? 1 : frame); be32(stsz_b, total);
    Bytes stsd_b = full({});
    be32(stsd_b, 1);
    stsd_b.insert(stsd_b.end(), entry.begin(), entry.end());
    const Bytes stbl = box("stbl", cat({ box("stsd", stsd_b), box("stsc", stsc_b), box("stsz", stsz_b), box("stco", stco_b) }));
    const Bytes soun = box("trak", box("mdia", cat({ hdlr("soun"), box("minf", stbl) })));
    const Bytes vide = box("trak", box("mdia", cat({ hdlr("vide"), box("minf", box("stbl", {})) })));
    return cat({ ftyp, mdat, box("moov", video ? cat({ vide, soun }) : soun) });
}
// A Wwise Vorbis media of `size` bytes (the 0x42-byte fmt, its sample count at fmt +0x18), `frames` long at 48 kHz
Bytes vorbis_wem(size_t size, uint32_t frames) {
    Bytes w = { 'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 0x42, 0, 0, 0, 0xFF, 0xFF, 6, 0 };
    put32(w, 48000); put32(w, 30000); w.insert(w.end(), { 0, 0, 0, 0, 0x30, 0, 0, 0 }); put32(w, 0x60F106); put32(w, frames);
    w.resize(8 + 12 + 0x42, 0);
    w.insert(w.end(), { 'd', 'a', 't', 'a' });
    put32(w, uint32_t(std::max<size_t>(size, w.size() + 4) - w.size() - 4));
    w.resize(std::max<size_t>(size, w.size()), 0x33);
    return w;
}
}  // namespace tmv

void test_title_movie() {
    printf("Title sounds: the movie's own audio track as the music\n");
    using namespace title_slots;
    using namespace tmv;
    namespace ww = title_slots::wwise;
    // 8 channels, 24-bit little-endian (the "Alpha 3 Startup" movie's lpcm): frame f, channel c = (f * 8 + c) * 0x10101 - 0x400000
    const uint32_t frames = 1000, ch = 8;
    Bytes d24;
    auto v24 = [&](uint32_t f, uint32_t c) { return int32_t((f * ch + c) * 2741u % 0xFFFFFF) - 0x800000; };
    for (uint32_t f = 0; f < frames; ++f)
        for (uint32_t c = 0; c < ch; ++c) { const uint32_t v = uint32_t(v24(f, c)); d24.insert(d24.end(), { uint8_t(v), uint8_t(v >> 8), uint8_t(v >> 16) }); }
    const Bytes mov = movie(lpcm_entry(48000, ch, 24, 0xC), d24, ch * 3, { 300, 300, 300, 100 }, true);
    title_audio::Pcm t;
    std::string what;
    bool same = title_audio::movie_track(mov.data(), mov.size(), t, &what) == title_audio::Track::Pcm && t.channels == ch && t.rate == 48000 &&
                t.frames() == frames;
    for (uint32_t f = 0; same && f < frames; ++f)
        for (uint32_t c = 0; c < ch; ++c) same &= t.s[f * ch + c] == int16_t(v24(f, c) >> 8);
    check(same && what == "PCM 24-bit 8 ch 48000 Hz 0.02 s", "lpcm 8 ch 24-bit LE behind a video track, chunks in runs: every frame, the high 16 bits");
    // sowt (16-bit LE, v0), twos (16-bit BE), in24 v1 with enda = 1 (LE) and without (BE), old QuickTime's stsz of 1
    Bytes d16le, d16be, d24be;
    for (uint32_t i = 0; i < 200; ++i) {
        const uint16_t v = uint16_t(i * 331 + 7);
        d16le.insert(d16le.end(), { uint8_t(v), uint8_t(v >> 8) });
        d16be.insert(d16be.end(), { uint8_t(v >> 8), uint8_t(v) });
        d24be.insert(d24be.end(), { uint8_t(v >> 8), uint8_t(v), 0x77 });
    }
    auto all16 = [&](const title_audio::Pcm& p) {
        bool ok = p.channels == 2 && p.frames() == 100;
        for (uint32_t i = 0; ok && i < 200; ++i) ok = p.s[i] == int16_t(uint16_t(i * 331 + 7));
        return ok;
    };
    check(title_audio::movie_track(movie(qt_entry("sowt", 0, 2, 16, 44100, 0, {}), d16le, 4, { 60, 40 }, false, true).data(), 0, t, &what) ==
              title_audio::Track::None, "an empty buffer: no movie");
    Bytes m = movie(qt_entry("sowt", 0, 2, 16, 44100, 0, {}), d16le, 4, { 60, 40 }, false, true);
    check(title_audio::movie_track(m.data(), m.size(), t, &what) == title_audio::Track::Pcm && all16(t) && t.rate == 44100,
          "sowt (16-bit LE, v0, stsz of 1): read");
    m = movie(qt_entry("twos", 0, 2, 16, 48000, 0, {}), d16be, 4, { 100 }, false);
    check(title_audio::movie_track(m.data(), m.size(), t, &what) == title_audio::Track::Pcm && all16(t), "twos (16-bit BE): read");
    Bytes enda = box("enda", { 0, 1 });
    Bytes d24le;
    for (size_t i = 0; i < d24be.size(); i += 3) d24le.insert(d24le.end(), { d24be[i + 2], d24be[i + 1], d24be[i] });
    m = movie(qt_entry("in24", 1, 2, 16, 48000, 3, box("wave", enda)), d24le, 6, { 100 }, false);
    check(title_audio::movie_track(m.data(), m.size(), t, &what) == title_audio::Track::Pcm && all16(t), "in24 v1 with enda 1 in a wave box: little-endian");
    m = movie(qt_entry("in24", 1, 2, 16, 48000, 3, {}), d24be, 6, { 100 }, false);
    check(title_audio::movie_track(m.data(), m.size(), t, &what) == title_audio::Track::Pcm && all16(t), "in24 v1 without enda: big-endian");
    m = movie(qt_entry("mp4a", 0, 2, 16, 48000, 0, {}), d16le, 4, { 100 }, true);
    check(title_audio::movie_track(m.data(), m.size(), t, &what) == title_audio::Track::Other && what == "audio in mp4a, not PCM" && t.s.empty(),
          "AAC (mp4a): an audio track not read, said");
    {
        const Bytes v = movie(qt_entry("sowt", 0, 2, 16, 48000, 0, {}), d16le, 4, { 100 }, true);
        const Bytes soun = { 's', 'o', 'u', 'n' };
        Bytes silent = v;                                         // its sound track's handler made a second video one
        const auto at = std::search(silent.begin(), silent.end(), soun.begin(), soun.end());
        if (at != silent.end()) { const char* vd = "vide"; std::copy(vd, vd + 4, at); }
        check(title_audio::movie_track(silent.data(), silent.size(), t, &what) == title_audio::Track::None && what == "no audio track",
              "a movie without a sound track (the game's own): none");
        Bytes cut = v;
        cut.resize(40);
        check(title_audio::movie_track(cut.data(), cut.size(), t, &what) == title_audio::Track::None, "a cut file: no moov, none");
        Bytes past = movie(qt_entry("sowt", 0, 2, 16, 48000, 0, {}), d16le, 4, { 100, 1000 }, false);
        check(title_audio::movie_track(past.data(), past.size(), t, &what) == title_audio::Track::Other && t.s.empty(),
              "a chunk past the file's end: not read");
    }

    // The bank: the game's sounds (music 100 and 200, an extra sound 300), the pack's Vorbis re-encode of other sizes
    const Bytes game_es = event_bank(135, { { 5, ww::kVorbis, 0, 100, 200 }, { 6, ww::kVorbis, 0, 200, 300 }, { 7, ww::kVorbis, 0, 300, 50 } });
    const Bytes nar_es = event_bank(135, { { 8, ww::kVorbis, 0, 400, 131 } });
    const std::vector<EventBank> events = { { "natives/stm/product/sound/wwise/ui_title_es.sbnk.1.x64", game_es, false },
                                            { "natives/stm/product/sound/wwise/narration_title_es.sbnk.1.x64", nar_es, false } };
    const Bytes keep = vorbis_wem(300, 24000);                   // media 200 as the game has it: plays as it is
    const Bytes pack = media_bank(11, { { 100, vorbis_wem(900, 96000) }, { 200, keep }, { 300, vorbis_wem(140, 24000) } });
    const Bytes narr = media_bank(12, { { 400, vorbis_wem(120, 48000) } });
    check(check_title_bank(pack, events).refuse && check_title_bank(narr, events).refuse, "the pack's Vorbis of other sizes: both banks refused");
    title_audio::Converted c = title_audio::convert_title_bank(pack, events, title_audio::Codec::Adpcm);
    check(!c.ok && c.why.empty() && c.info.empty(), "without the movie's track: not converted (no plain audio), as before");
    title_audio::Pcm music;                                      // a stereo track of 0.2 s (as the loader passes it: mixed down)
    music.rate = 48000;
    music.channels = 2;
    music.s.resize(2 * 9600);
    for (size_t i = 0; i < music.s.size(); ++i) music.s[i] = int16_t(i * 13);
    c = title_audio::convert_title_bank(pack, events, title_audio::Codec::Adpcm, &music, true);
    std::vector<ww::Media> mm;
    const Bytes music_wem = title_audio::wem(music, title_audio::Codec::Adpcm);
    const Bytes quiet_wem = title_audio::wem(title_audio::silence(24000, 48000), title_audio::Codec::Adpcm);
    bool kept = false, as_music = false, quiet = false;
    if (c.ok && ww::media_of(c.bank, mm) && mm.size() == 3) {
        std::vector<ww::Chunk> cs;
        ww::chunks(c.bank, cs);
        const ww::Chunk* data = ww::chunk(cs, "DATA");
        const ww::Chunk* didx = ww::chunk(cs, "DIDX");
        auto bytes = [&](size_t k) { const uint32_t off = ww::rd32(c.bank, didx->data + k * 12 + 4);
                                     return Bytes(c.bank.begin() + data->data + off, c.bank.begin() + data->data + off + mm[k].size); };
        as_music = mm[0].id == 100 && mm[0].format == 0x0002 && mm[0].channels == 2 && bytes(0) == music_wem;
        kept = mm[1].id == 200 && bytes(1) == keep;
        quiet = mm[2].id == 300 && bytes(2) == quiet_wem;
    }
    check(c.ok && c.movie_used && c.silenced == 1 && c.media == 2 && as_music && kept && quiet,
          "music bank: its longest media the movie's track, the other one silence of its length (0.5 s), the playable one kept");
    check(c.patches.size() == 2 && c.patches[0].plugin == title_audio::kPluginAdpcm && c.patches[0].size == music_wem.size() &&
          c.patches[1].size == quiet_wem.size(), "the sounds that play them: ADPCM, their new sizes");
    {
        std::vector<EventBank> patched = events;
        for (size_t e = 0; e < patched.size(); ++e) apply_sound_patches(patched[e].data, e, c.patches);
        const BankVerdict again = check_title_bank(c.bank, patched);
        check(!again.refuse && again.patches.empty(), "the converted bank against the patched event bank: plays as it is");
    }
    c = title_audio::convert_title_bank(narr, events, title_audio::Codec::Adpcm, &music, false);
    check(c.ok && !c.movie_used && c.silenced == 1 && c.patches.size() == 1 && c.patches[0].bank == 1 &&
          c.patches[0].size == title_audio::wem(title_audio::silence(48000, 48000), title_audio::Codec::Adpcm).size(),
          "narrator's bank: its media silence of its own length (1 s), not the movie's track");
    {
        const Bytes streamed_es = event_bank(135, { { 5, ww::kVorbis, 1, 100, 200 } });
        c = title_audio::convert_title_bank(pack, { { "natives/stm/product/sound/wwise/ui_title_es.sbnk.1.x64", streamed_es, false } },
                                            title_audio::Codec::Adpcm, &music, true);
        check(!c.ok && c.why.find("streamed") != std::string::npos, "a media played streamed: not converted");
        c = title_audio::convert_title_bank(pack, { { "natives/stm/product/sound/wwise/ui_title_es.sbnk.1.x64", game_es, true } },
                                            title_audio::Codec::Adpcm, &music, true);
        check(!c.ok && c.why.find("pack's own event bank") != std::string::npos, "a media played by the pack's own event bank: not converted");
        const Bytes unknown = media_bank(11, { { 100, vorbis_wem(900, 96000) }, { 300, wem(0xFFFF, 140) } });
        c = title_audio::convert_title_bank(unknown, events, title_audio::Codec::Adpcm, &music, true);
        check(!c.ok && c.why.find("not readable") != std::string::npos, "a media to silence whose length is not readable: not converted");
    }
    uint64_t n = 0;
    uint32_t r = 0;
    check(title_audio::media_length(music_wem.data(), music_wem.size(), n, r) && n == 9600 && r == 48000 &&
          title_audio::media_length(keep.data(), keep.size(), n, r) && n == 24000,
          "media_length: Wwise ADPCM (whole blocks), Wwise Vorbis (its sample count)");
}

void test_title_sounds() {
    printf("Title sound banks against the game's sounds\n");
    using namespace title_slots;
    namespace ww = title_slots::wwise;
    check(ww::codec_of_format(0xFFFF) == ww::kVorbis && ww::codec_of_format(0xFFFE) == ww::kPcm && ww::codec_of_format(1) == ww::kPcm &&
          ww::codec_of_format(2) == ww::kAdpcm && ww::codec_of_format(0x3040) == 0, "codec from a WEM's fmt tag: Vorbis, PCM, ADPCM; others unknown");
    const std::vector<uint8_t> vorbis = wem(0xFFFF, 200), pcm = wem(0xFFFE, 900), music = wem(0xFFFF, 300);
    check(ww::wem_format(pcm.data(), pcm.size()) == 0xFFFE && ww::wem_format(vorbis.data(), 8) == 0, "fmt tag read; a cut WEM: none");
    const std::vector<uint8_t> game_m = media_bank(11, { { 100, vorbis }, { 200, music } });
    std::vector<ww::Media> m;
    check(ww::media_of(game_m, m) && m.size() == 2 && m[0].id == 100 && m[0].size == 200 && m[0].codec == ww::kVorbis && m[1].id == 200,
          "media bank: DIDX against DATA, each media's codec");
    const std::vector<uint8_t> game_es = event_bank(135, { { 5, ww::kVorbis, 0, 100, 200 }, { 6, ww::kVorbis, 0, 200, 300 }, { 7, ww::kVorbis, 0, 999, 50 } });
    std::vector<ww::Sound> s;
    check(ww::sounds_of(game_es, s) && s.size() == 3 && s[0].object == 5 && s[0].media == 100 && s[0].size == 200 && s[0].plugin == ww::kVorbis,
          "event bank: the CAkSound objects past another object");
    const std::vector<EventBank> events = { { "natives/stm/product/sound/wwise/ui_title_es.sbnk.1.x64", game_es, false } };

    BankVerdict v = check_title_bank(game_m, events);
    check(v.media_bank && !v.refuse && v.patches.empty(), "the game's own media: nothing to adapt");
    v = check_title_bank(game_es, events);
    check(!v.media_bank && !v.refuse, "an event bank shipped by a pack: no media, not checked");

    // "Alpha 3": media 100 in PCM of another size, media 200 the game's, media 300 no sound plays
    const std::vector<uint8_t> alpha = media_bank(11, { { 100, pcm }, { 200, music }, { 300, pcm } });
    // as shipped: another codec refused (kAdaptTitleCodec off: silent in game twice, 20/11), the game's codec of another size
    // refused too (kAdaptTitleSizes off: Alpha 3 re-encoded to the game's Vorbis, sizes adapted, still silent, 21/11)
    check(!kAdaptTitleCodec && !kAdaptTitleSizes, "as shipped: another codec refused, another size of the game's codec refused");
    v = check_title_bank(alpha, events);
    check(v.refuse && v.patches.empty() && v.why == "PCM where the game plays Vorbis" && v.from == ww::kVorbis && v.to == ww::kPcm,
          "PCM where the sound says Vorbis: the bank refused, the game's own plays");
    const std::vector<uint8_t> vorbis450 = media_bank(11, { { 100, wem(0xFFFF, 450) } });
    v = check_title_bank(vorbis450, events);
    check(v.refuse && v.patches.empty(), "as shipped: Vorbis of another size refused, the game's own plays");
    v = check_title_bank(vorbis450, events, {}, false, true);     // the size adaptation, kept for a later try
    check(!v.refuse && v.adapted == 1 && v.patches.size() == 1 && v.patches[0].plugin == ww::kVorbis && v.patches[0].size == 450 &&
          v.fields.empty() && v.from == ww::kVorbis && v.to == ww::kVorbis, "Vorbis of another size: that sound's size adapted, its codec kept");
    {
        std::vector<uint8_t> sized = game_es;
        apply_sound_patches(sized, 0, v.patches);
        size_t d = 0;
        for (size_t i = 0; i < sized.size(); ++i) d += sized[i] != game_es[i];
        check(ww::sounds_of(sized, s) && s[0].plugin == ww::kVorbis && s[0].size == 450 && s[1].size == 300 && d >= 1 && d <= 4,
              "the size patch: only uInMemoryMediaSize's bytes of that sound changed");
    }
    v = check_title_bank(vorbis450, events, {}, false, false);
    check(v.refuse && v.why.find("another size") != std::string::npos, "Vorbis of another size, sizes not adapted: refused");
    v = check_title_bank(media_bank(11, { { 100, vorbis }, { 300, pcm } }), events, {}, false);
    check(!v.refuse && v.patches.empty(), "the game's codec and size, plus a media no sound plays: plays as it is");
    // the adaptation itself, kept for a later try (adapt = true)
    v = check_title_bank(alpha, events, {}, true);
    check(!v.refuse && v.adapted == 1 && v.patches.size() == 1 && v.patches[0].plugin == ww::kPcm && v.patches[0].size == 900 &&
          v.from == ww::kVorbis && v.to == ww::kPcm, "PCM where the sound says Vorbis: that sound adapted, codec and size; the others left");
    std::vector<uint8_t> patched = game_es;
    apply_sound_patches(patched, 0, v.patches);
    check(ww::sounds_of(patched, s) && s[0].plugin == ww::kPcm && s[0].size == 900 && s[0].media == 100 && s[0].stream == 0 &&
          s[1].plugin == ww::kVorbis && s[1].size == 300 && s[2].size == 50, "the patched copy: that sound's codec and size, the media id kept");
    size_t changed = 0;
    for (size_t i = 0; i < patched.size(); ++i) changed += patched[i] != game_es[i];
    check(patched.size() == game_es.size() && changed <= 8 && changed >= 2, "the patched copy: same size, at most the 8 bytes of the two fields");
    std::vector<uint8_t> other = game_es;
    apply_sound_patches(other, 1, v.patches);
    check(other == game_es, "patches of another event bank: nothing changed");

    // the same media played by two banks' sounds: both adapted
    const std::vector<uint8_t> narr_es = event_bank(135, { { 8, ww::kVorbis, 0, 100, 200 } });
    const std::vector<EventBank> two = { events[0], { "natives/stm/product/sound/wwise/narration_title_es.sbnk.1.x64", narr_es, false } };
    v = check_title_bank(alpha, two, {}, true);
    check(!v.refuse && v.adapted == 1 && v.patches.size() == 2 && v.patches[0].bank == 0 && v.patches[1].bank == 1,
          "a media two banks' sounds play: both sounds adapted, counted once");

    // what cannot be adapted: the bank refused
    v = check_title_bank(media_bank(11, { { 100, wem(0x3040, 900) } }), events, {}, true);
    check(v.refuse && v.patches.empty() && v.why.find("not known") != std::string::npos, "a format not known here: refused");
    v = check_title_bank(media_bank(11, { { 100, wem(0x3040, 200) } }), events, {}, true);
    check(v.refuse, "an unknown format even with the declared size: refused (its codec cannot be named)");
    const uint32_t opus = 0x00140001;
    const std::vector<EventBank> opus_es = { { events[0].path, event_bank(135, { { 5, opus, 0, 100, 200 } }), false } };
    std::vector<ww::Media> game_opus;
    ww::media_of(media_bank(11, { { 100, wem(0x3040, 200) } }), game_opus);
    v = check_title_bank(media_bank(11, { { 100, wem(0x3040, 700) } }), opus_es, game_opus, true);
    check(!v.refuse && v.patches.size() == 1 && v.patches[0].plugin == opus && v.patches[0].size == 700,
          "a format not known here but the game's own for that media: its codec kept, the size adapted");
    v = check_title_bank(media_bank(11, { { 100, wem(0x3040, 700) } }), opus_es, game_opus, false, false);
    check(v.refuse && v.why.find("another size") != std::string::npos, "the same without the adaptation: refused (another size)");
    v = check_title_bank(media_bank(11, { { 100, wem(0x3040, 200) } }), opus_es, game_opus);
    check(!v.refuse && v.patches.empty(), "the game's own unknown format and size: plays as it is");

    // the channel field (fmt +0x14): a Windows speaker mask rewritten to Wwise's packed config, those 4 bytes only
    check(wwise_channel_config(0x4) == 0x4101 && wwise_channel_config(0x63F) == 0x63F108 && wwise_channel_config(0x3) == 0x3102,
          "packed config: (mask << 12) | popcount(mask) | 0x100 (mono 0x4101, 7.1 0x63F108)");
    check(packed_channel_config(0x4101, 1) && packed_channel_config(0x63F108, 8) && !packed_channel_config(0x4, 1) &&
          !packed_channel_config(0x63F, 8), "a packed config read as one; a Windows mask not");
    const std::vector<uint8_t> a3 = media_bank(11, { { 100, wem(0xFFFE, 900, 8, 0x63F) }, { 200, music }, { 300, wem(0xFFFE, 400, 1, 0x4) },
                                                     { 400, wem(0xFFFE, 300, 1, 0x4) } });
    const std::vector<EventBank> a3_es = { { events[0].path, event_bank(135, { { 5, ww::kVorbis, 0, 100, 200 }, { 6, ww::kVorbis, 0, 200, 300 },
                                                                              { 9, ww::kVorbis, 0, 300, 50 } }), false } };
    v = check_title_bank(a3, a3_es, {}, true);
    std::vector<ww::Media> a3m;
    ww::media_of(a3, a3m);
    check(!v.refuse && v.patches.size() == 2 && v.fields.size() == 2 && v.fields[0].first == a3m[0].fmt + 20 && v.fields[0].second == 0x63F108 &&
          v.fields[1].first == a3m[2].fmt + 20 && v.fields[1].second == 0x4101 && v.media_info.size() == 2,
          "plain-WAV PCM: the played media's channel fields rewritten (7.1, mono), not the one no sound plays");
    std::vector<uint8_t> a3c = a3;
    apply_media_fields(a3c, v.fields);
    size_t diff = 0;
    for (size_t i = 0; i < a3c.size(); ++i) diff += a3c[i] != a3[i];
    std::vector<ww::Media> a3cm;
    check(a3c.size() == a3.size() && diff <= 8 && ww::media_of(a3c, a3cm) && a3cm.size() == 4 && a3cm[0].size == a3m[0].size &&
          a3cm[2].channels == 1 && ww::rd32(a3c, a3m[2].fmt + 20) == 0x4101 && ww::rd32(a3c, a3m[0].fmt + 20) == 0x63F108 &&
          ww::rd32(a3c, a3m[3].fmt + 20) == 0x4, "the copy: only those fields changed, DIDX and sizes kept");
    check(v.media_info[0].find("8 ch, 48000 Hz, 768000 bytes/s, block 16, 16 bits, channel field 0x63f -> 0x63f108") != std::string::npos,
          "the log line per media: channels, rate, bytes/s, block, bits, the field");
    v = check_title_bank(media_bank(11, { { 100, wem(0xFFFE, 900, 1, 0x4101) } }), events, {}, true);
    check(!v.refuse && v.fields.empty() && v.patches.size() == 1, "a field already packed: left, the sounds still adapted");
    v = check_title_bank(media_bank(11, { { 100, wem(1, 900) } }), events, {}, true);
    check(v.refuse && v.why.find("channel layout") != std::string::npos, "PCM without an extensible fmt: refused");
    v = check_title_bank(media_bank(11, { { 100, wem(0xFFFE, 900, 2, 0x4) } }), events, {}, true);
    check(v.refuse && v.why.find("channel layout") != std::string::npos, "a mask that does not count the channels: refused");
    v = check_title_bank(media_bank(11, { { 100, wem(0xFFFE, 900, 1, 0x4) } }), events, {}, false);
    check(v.refuse && v.fields.empty(), "without the adaptation: refused, no field rewritten");
    v = check_title_bank(alpha, { { events[0].path, event_bank(135, { { 5, ww::kVorbis, 2, 100, 200 } }), false } }, {}, true);
    check(v.refuse && v.why.find("streamed") != std::string::npos, "a streamed sound: refused");
    v = check_title_bank(alpha, { { events[0].path, game_es, true } }, {}, true);
    check(v.refuse && v.why.find("pack's own") != std::string::npos, "against the pack's own event bank: refused (never patched)");
    v = check_title_bank(alpha, { { events[0].path, event_bank(135, { { 5, ww::kPcm, 0, 100, 900 } }), true } });
    check(!v.refuse && v.patches.empty(), "the pack's own event bank that says PCM and the size: plays as it is");

    // banks that cannot be read: no sounds, nothing decided from them
    check(!ww::sounds_of(event_bank(88, { { 5, ww::kVorbis, 0, 100, 200 } }), s), "an event bank of an unknown layout (version 88): not read");
    std::vector<uint8_t> cut = game_es;
    cut.resize(cut.size() - 10);
    check(!ww::sounds_of(cut, s) && !ww::media_of(std::vector<uint8_t>(game_m.begin(), game_m.end() - 5), m), "a bank cut short: not read");
    v = check_title_bank(alpha, { { events[0].path, cut, false } });
    check(!v.refuse && v.patches.empty(), "no event bank readable: the bank kept as it is");
}

// Offline, on the real game: its title event banks from re_chunk_000.pak, each bank given (and the game's own media banks) checked
// and, when adapted, patched and read back. Read-only.
int check_title_banks(int argc, wchar_t** argv) {
    using namespace title_slots;
    PakReader base;
    const std::wstring game = argv[2];
    if (!base.open(narrow(game + L"\\re_chunk_000.pak").c_str())) { printf("re_chunk_000.pak not readable\n"); return 1; }
    std::vector<EventBank> events;
    std::vector<std::pair<std::string, std::vector<uint8_t>>> files;
    for (auto& path : known_paths()) {
        if (!is_title_sound(path)) continue;
        const PakEntry* e = base.find(pak_path_hash(std::string_view(path)));
        if (!e) continue;
        std::vector<uint8_t> d = base.read(*e);
        std::vector<wwise::Sound> s;
        if (wwise::sounds_of(d, s)) {
            printf("game event bank %s: %zu sound(s)\n", path.c_str(), s.size());
            events.push_back({ path, std::move(d), false });
        } else {
            files.push_back({ "game:" + path, std::move(d) });
        }
    }
    for (int i = 3; i < argc; ++i) {
        FILE* f = nullptr;
        if (_wfopen_s(&f, argv[i], L"rb") || !f) { printf("cannot read %s\n", narrow(argv[i]).c_str()); return 1; }
        std::vector<uint8_t> d;
        uint8_t buf[65536];
        for (size_t n; (n = fread(buf, 1, sizeof(buf), f)) > 0;) d.insert(d.end(), buf, buf + n);
        fclose(f);
        files.push_back({ narrow(argv[i]), std::move(d) });
    }
    std::vector<wwise::Media> game_media;
    for (auto& [name, d] : files) {
        std::vector<wwise::Media> m;
        if (name.compare(0, 5, "game:") == 0 && wwise::media_of(d, m)) game_media.insert(game_media.end(), m.begin(), m.end());
    }
    const bool adapt = kAdaptTitleCodec || _wgetenv(L"STAGETEST_ADAPT") != nullptr;   // STAGETEST_ADAPT: show the codec adaptation anyway
    int bad = 0;
    for (auto& [name, d] : files) {
        const BankVerdict v = check_title_bank(d, events, game_media, adapt);
        printf("%s: %s%s", name.c_str(), !v.media_bank ? "no media" : v.refuse ? "REFUSED: " : v.patches.empty() ? "plays as it is" : "adapted",
               v.refuse ? v.why.c_str() : "");
        if (!v.patches.empty()) printf(" (%zu media, %s -> %s, %zu sound(s))", v.adapted, wwise::codec_name(v.from).c_str(), wwise::codec_name(v.to).c_str(),
                                       v.patches.size());
        printf("\n");
        for (auto& line : v.media_info) printf("  %s\n", line.c_str());
        if (!v.fields.empty()) {
            std::vector<uint8_t> copy = d;
            apply_media_fields(copy, v.fields);
            size_t changed = 0;
            for (size_t k = 0; k < copy.size(); ++k) changed += copy[k] != d[k];
            std::vector<wwise::Media> before, after;
            const bool ok = wwise::media_of(d, before) && wwise::media_of(copy, after) && after.size() == before.size() && copy.size() == d.size();
            printf("  channel field rewritten for %zu media: %s, %zu byte(s) changed\n", v.fields.size(), ok ? "reads back" : "BROKEN", changed);
            if (!ok || changed > 4 * v.fields.size()) ++bad;
        }
        for (size_t e = 0; e < events.size(); ++e) {
            if (std::none_of(v.patches.begin(), v.patches.end(), [&](const SoundPatch& p) { return p.bank == e; })) continue;
            std::vector<uint8_t> copy = events[e].data;
            apply_sound_patches(copy, e, v.patches);
            std::vector<wwise::Sound> before, after;
            wwise::sounds_of(events[e].data, before);
            const bool ok = wwise::sounds_of(copy, after) && after.size() == before.size() && copy.size() == events[e].data.size();
            size_t changed = 0;
            for (size_t k = 0; k < copy.size(); ++k) changed += copy[k] != events[e].data[k];
            printf("  %s patched: %s, %zu byte(s) changed\n", events[e].path.c_str(), ok ? "reads back" : "BROKEN", changed);
            if (!ok || changed > 8 * v.patches.size()) ++bad;
            for (size_t k = 0; k < after.size(); ++k)
                if (after[k].plugin != before[k].plugin || after[k].size != before[k].size)
                    printf("    sound %u (media %u): %s %u -> %s %u\n", after[k].object, after[k].media, wwise::codec_name(before[k].plugin).c_str(),
                           before[k].size, wwise::codec_name(after[k].plugin).c_str(), after[k].size);
        }
    }
    return bad ? 1 : 0;
}

// Offline, on the real game (read-only): each given media bank that check_title_bank refuses converted as the stage loader does
// (title_audio::convert_title_bank, ADPCM, or PCM with --pcm); the converted bank and the patched copies of the game's event
// banks written to <out dir> under their file names, then read back.
//   stagetest --convert-title-banks <game dir> <out dir> [--pcm] <bank file>...
int convert_title_banks(int argc, wchar_t** argv) {
    using namespace title_slots;
    PakReader base;
    const std::wstring game = argv[2], out = argv[3];
    int first = 4;
    title_audio::Codec codec = title_audio::Codec::Adpcm;
    if (argc > 4 && wcscmp(argv[4], L"--pcm") == 0) { codec = title_audio::Codec::Pcm; first = 5; }
    if (!base.open(narrow(game + L"\\re_chunk_000.pak").c_str())) { printf("re_chunk_000.pak not readable\n"); return 1; }
    std::vector<EventBank> events;
    std::vector<wwise::Media> game_media;
    for (auto& path : known_paths()) {
        if (!is_title_sound(path)) continue;
        const PakEntry* e = base.find(pak_path_hash(std::string_view(path)));
        if (!e) continue;
        std::vector<uint8_t> d = base.read(*e);
        std::vector<wwise::Sound> s;
        std::vector<wwise::Media> m;
        if (wwise::sounds_of(d, s)) events.push_back({ path, std::move(d), false });
        else if (wwise::media_of(d, m)) game_media.insert(game_media.end(), m.begin(), m.end());
    }
    auto save = [&](const std::string& name, const std::vector<uint8_t>& d) {
        const std::wstring p = out + L"\\" + std::wstring(name.begin(), name.end());
        FILE* f = nullptr;
        if (_wfopen_s(&f, p.c_str(), L"wb") || !f) return false;
        fwrite(d.data(), 1, d.size(), f);
        fclose(f);
        return true;
    };
    CreateDirectoryW(out.c_str(), nullptr);
    std::vector<SoundPatch> patches;
    int bad = 0;
    for (int i = first; i < argc; ++i) {
        FILE* f = nullptr;
        if (_wfopen_s(&f, argv[i], L"rb") || !f) { printf("cannot read %s\n", narrow(argv[i]).c_str()); return 1; }
        std::vector<uint8_t> d;
        uint8_t buf[65536];
        for (size_t n; (n = fread(buf, 1, sizeof(buf), f)) > 0;) d.insert(d.end(), buf, buf + n);
        fclose(f);
        const std::string name = narrow(argv[i]).substr(narrow(argv[i]).find_last_of("\\/") + 1);
        const BankVerdict v = check_title_bank(d, events, game_media);
        if (!v.refuse) { printf("%s: not refused (%s): nothing to convert\n", name.c_str(), v.media_bank ? "plays or is adapted" : "no media"); continue; }
        const title_audio::Converted c = title_audio::convert_title_bank(d, events, codec);
        printf("%s: refused (%s) -> %s\n", name.c_str(), v.why.c_str(), c.ok ? "CONVERTED" : ("not converted: " + c.why).c_str());
        for (auto& line : c.info) printf("  %s\n", line.c_str());
        if (!c.ok) { ++bad; continue; }
        std::vector<wwise::Media> back;
        const bool reads = wwise::media_of(c.bank, back);
        printf("  rebuilt bank: %zu bytes, %zu media, reads back: %s\n", c.bank.size(), back.size(), reads ? "yes" : "NO");
        if (!reads || !save(name, c.bank)) ++bad;
        // the converted bank must now pass the check against the patched event banks
        patches.insert(patches.end(), c.patches.begin(), c.patches.end());
        std::vector<EventBank> patched = events;
        for (size_t e = 0; e < patched.size(); ++e) apply_sound_patches(patched[e].data, e, c.patches);
        const BankVerdict again = check_title_bank(c.bank, patched, game_media);
        printf("  against the patched event banks: %s%s\n", again.refuse ? "REFUSED: " : "plays as it is", again.refuse ? again.why.c_str() : "");
        if (again.refuse || !again.patches.empty()) ++bad;
    }
    for (size_t e = 0; e < events.size(); ++e) {
        if (std::none_of(patches.begin(), patches.end(), [&](const SoundPatch& p) { return p.bank == e; })) continue;
        std::vector<uint8_t> copy = events[e].data;
        apply_sound_patches(copy, e, patches);
        std::vector<wwise::Sound> before, after;
        wwise::sounds_of(events[e].data, before);
        const bool ok = wwise::sounds_of(copy, after) && after.size() == before.size() && copy.size() == events[e].data.size();
        const std::string name = events[e].path.substr(events[e].path.rfind('/') + 1);
        printf("event bank %s: %s\n", name.c_str(), ok ? "patched, reads back" : "BROKEN");
        for (size_t k = 0; k < after.size(); ++k)
            if (after[k].plugin != before[k].plugin || after[k].size != before[k].size)
                printf("    sound %u (media %u): %s %u -> %s %u\n", after[k].object, after[k].media, wwise::codec_name(before[k].plugin).c_str(),
                       before[k].size, wwise::codec_name(after[k].plugin).c_str(), after[k].size);
        if (!ok || !save(name, copy)) ++bad;
    }
    return bad ? 1 : 0;
}

// The loaders' cache folders (common/cache_dirs.hpp), on a scratch folder under %TEMP%: what goes, what stays, links never followed
void test_cache_dirs() {
    printf("Cache folders\n");
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring base = std::wstring(tmp) + L"sf6_cache_dirs_test_" + std::to_wstring(GetCurrentProcessId());
    cache_dirs::remove_tree(base);
    auto put = [](const std::wstring& path, const char* text) {
        for (size_t i = 3; i < path.size(); ++i)
            if (path[i] == L'\\') CreateDirectoryW(path.substr(0, i).c_str(), nullptr);
        FILE* f = nullptr;
        if (_wfopen_s(&f, path.c_str(), L"wb") == 0 && f) { fputs(text, f); fclose(f); }
    };
    auto there = [](const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; };
    auto junction = [](const std::wstring& link, const std::wstring& target) {
        const std::wstring cmd = L"cmd /c mklink /J \"" + link + L"\" \"" + target + L"\" >nul 2>&1";
        return _wsystem(cmd.c_str()) == 0 && (GetFileAttributesW(link.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
    };
    const std::wstring outside = base + L"\\outside", cache = base + L"\\mods\\.cache";
    put(outside + L"\\precious.txt", "a player's file");
    const std::wstring used = cache + L"\\0123456789abcdef", stale = cache + L"\\fedcba9876543210";
    put(used + L"\\natives\\a.bin", "in use");
    put(stale + L"\\natives\\deep\\b.bin", "stale");
    put(stale + L"\\.complete", "ok\n");
    SetFileAttributesW((stale + L"\\natives\\deep\\b.bin").c_str(), FILE_ATTRIBUTE_READONLY);
    SetFileAttributesW((stale + L"\\natives\\deep").c_str(), FILE_ATTRIBUTE_READONLY);
    put(cache + L"\\_pictures\\0000000000000000.pic", "pic");
    put(cache + L"\\Not_a_key\\c.bin", "someone's");
    put(cache + L"\\abcdefabcdefabcd", "a file with a key's name");
    put(cache + L"\\ABCDEF0123456789\\d.bin", "upper case: not a key the loader writes");
    const bool linked = junction(stale + L"\\natives\\link", outside) && junction(cache + L"\\1111111111111111", outside);
    check(cache_dirs::is_hex16(L"0123456789abcdef") && !cache_dirs::is_hex16(L"0123456789ABCDEF") && !cache_dirs::is_hex16(L"_pictures") &&
          !cache_dirs::is_hex16(L"0123456789abcde") && !cache_dirs::is_hex16(L"0123456789abcdef0"), "is_hex16: 16 lower-case hex digits only");
    const cache_dirs::Pruned r = cache_dirs::prune(cache, cache_dirs::is_hex16, [](const std::wstring& n) { return n == L"0123456789abcdef"; });
    check(r.there && !r.link && !r.list_error && r.kept == 1 && r.removed.size() == 1 && r.removed[0] == L"fedcba9876543210" && r.failed.empty(),
          "prune: the entry in use kept, the stale one removed (read-only file and folder inside)");
    check(r.bytes == 8, "prune: the bytes of the removed files counted (5 + 3)");
    check(!there(stale) && there(used + L"\\natives\\a.bin"), "prune: the stale folder gone, the one in use whole");
    check(there(cache + L"\\_pictures\\0000000000000000.pic") && there(cache + L"\\Not_a_key\\c.bin") && there(cache + L"\\abcdefabcdefabcd") &&
          there(cache + L"\\ABCDEF0123456789\\d.bin"), "prune: _pictures, other names and a file with a key's name left alone");
    if (linked) {
        check(there(outside + L"\\precious.txt"), "a junction inside a stale entry: removed itself, its target untouched");
        check(there(cache + L"\\1111111111111111") && there(cache + L"\\1111111111111111\\precious.txt"),
              "a junction with a key's name in the cache: left alone (never followed)");
        const std::wstring link_root = base + L"\\linked\\.cache";
        CreateDirectoryW((base + L"\\linked").c_str(), nullptr);
        put(outside + L"\\2222222222222222\\e.bin", "behind a linked cache folder");
        const bool root_linked = junction(link_root, outside);
        const cache_dirs::Pruned l = cache_dirs::prune(link_root, cache_dirs::is_hex16, [](const std::wstring&) { return false; });
        check(root_linked && l.there && l.link && l.removed.empty() && there(outside + L"\\2222222222222222\\e.bin"),
              "a cache folder that is a junction: nothing removed behind it");
        RemoveDirectoryW(link_root.c_str());
        RemoveDirectoryW((cache + L"\\1111111111111111").c_str());
    } else {
        check(false, "junctions (mklink /J) could not be made: the link cases were not run");
    }
    const cache_dirs::Pruned none = cache_dirs::prune(base + L"\\no_such\\.cache", cache_dirs::is_hex16, [](const std::wstring&) { return false; });
    check(!none.there && none.removed.empty(), "prune: a cache folder that is not there: nothing");
    check(cache_dirs::remove_tree(base + L"\\no_such") && !cache_dirs::remove_tree(outside + L"\\precious.txt") && there(outside + L"\\precious.txt"),
          "remove_tree: a folder not there is gone already; a file is never removed");
    std::wstring deep = base + L"\\long";                       // past MAX_PATH
    while (deep.size() < 300) deep += L"\\a_rather_long_folder_name";
    put(L"\\\\?\\" + deep + L"\\f.bin", "deep");
    check(cache_dirs::remove_tree(base + L"\\long") && !there(L"\\\\?\\" + base + L"\\long"), "remove_tree: a tree past MAX_PATH");
    check(cache_dirs::remove_tree(base) && !there(base), "remove_tree: the scratch folder removed");
}

// The title screen's backgrounds the pass found: each one's files (title_start / loop / end) and whose copy serves them
void print_titles() {
    const TitleTables& t = stage_loader_titles();
    if (t.backgrounds.empty()) return;
    std::vector<std::string> keys;
    for (auto& [key, r] : t.backgrounds) keys.push_back(key);
    for (auto& [key, r] : t.backgrounds) {
        const bool playlist = std::find(t.playlist_pool.begin(), t.playlist_pool.end(), key) != t.playlist_pool.end();
        printf("title background %s%s:", key.c_str(), playlist ? " (playlist)" : "");
        for (auto& [real, copy] : r) {
            std::string file = "?", from = "?";
            for (auto& p : title_slots::known_paths()) {
                if (!title_slots::is_title_file(p) || pak_path_hash(std::string_view(p)) != real) continue;
                file = p.substr(p.rfind('/') + 1);     // title_start, ui_title_m...
                file = file.substr(0, file.find('.'));
                for (auto& k : keys)
                    if (pak_path_hash(std::string_view(title_slots::private_title_path(k, p))) == copy) from = k;
            }
            printf(" %s<-%s", file.c_str(), from.c_str());
        }
        printf("\n");
    }
    printf("title launch: %s\n", t.launch.c_str());
}

// The UI packs found by the pass: the tree, then what unticking everything in the game would serve
void print_ui() {
    const ui_slots::Tables& ui = stage_loader_ui();
    if (!ui.present) return;
    for (auto& p : ui.packs) {
        printf("UI pack %s  \"%s\"  by %s%s%s\n", p.key.c_str(), p.name.c_str(), p.author.c_str(), p.gathered ? "  (gathered roots)" : "",
               p.picture ? "  picture" : "");
        for (auto& nd : p.nodes) {
            printf("  %*s%s %s", nd.depth * 2, "", nd.title ? "#  " : nd.one ? "(o)" : "[ ]", nd.name.c_str());
            if (!nd.title) printf("  %zu file(s)", nd.files);
            if (nd.one) printf("  group %s", nd.group.c_str());
            printf("%s  %s\n", nd.preview ? "  preview" : "", nd.id.c_str());
        }
    }
    size_t ticked = 0;
    for (auto& [key, ids] : ui.launch) ticked += ids.size();
    const ui_slots::HashMap none = ui_slots::serve(ui.options, {}, ui.written, ui.game);
    const std::string ov = ui_slots::overrides_text(none, ui.names);
    printf("UI launch: %zu option(s) ticked, %zu file(s) at the real paths, %zu copies of the game's own; untick all in the game: %zu file(s) served, "
           "%zu texture override(s)\n", ticked, ui.written.size(), ui.game.size(), none.size(), (size_t)std::count(ov.begin(), ov.end(), '\n'));
    size_t shown = 0;
    for (size_t a = 0; a < ov.size() && shown < 3; ++shown) {
        const size_t e = ov.find('\n', a);
        printf("  %s\n", ov.substr(a, e - a).c_str());
        a = e + 1;
    }
}

// A stand-in for the game's re_chunk_000.pak: each natives path given holds a few bytes of its own, or, given as
// <natives path>=<file>, that file's bytes (real banks, for the title sounds' check)
int make_base(int argc, wchar_t** argv) {
    PakWriter w;
    for (int i = 3; i < argc; ++i) {
        std::string p = narrow(argv[i]), data = "the game's own " + p;
        const size_t eq = p.find('=');
        if (eq != std::string::npos) {
            FILE* f = nullptr;
            if (_wfopen_s(&f, widen(p.substr(eq + 1)).c_str(), L"rb") || !f) { printf("cannot read %s\n", p.substr(eq + 1).c_str()); return 1; }
            data.clear();
            char buf[65536];
            for (size_t n; (n = fread(buf, 1, sizeof(buf), f)) > 0;) data.append(buf, n);
            fclose(f);
            p = p.substr(0, eq);
        }
        w.add_uncompressed(pak_path_hash(std::string_view(p)), std::vector<uint8_t>(data.begin(), data.end()));
    }
    const bool ok = w.write(narrow(argv[2]).c_str());
    printf("%s: %d entr%s%s\n", narrow(argv[2]).c_str(), argc - 3, argc - 3 == 1 ? "y" : "ies", ok ? "" : " NOT WRITTEN");
    return ok ? 0 : 1;
}

}  // namespace

// ---- Added music: a track's title (its tag, else its name with the ordering prefix cut) and its place (common/music_title.hpp) ----
namespace mtt {
using Bytes = std::vector<uint8_t>;
void add(Bytes& b, const std::string& s) { b.insert(b.end(), s.begin(), s.end()); }
void add(Bytes& b, std::initializer_list<int> v) { for (int x : v) b.push_back(uint8_t(x)); }
void be32(Bytes& b, uint32_t v) { add(b, { int(v >> 24), int(v >> 16 & 255), int(v >> 8 & 255), int(v & 255) }); }
void le32(Bytes& b, uint32_t v) { add(b, { int(v & 255), int(v >> 8 & 255), int(v >> 16 & 255), int(v >> 24) }); }
void syncsafe(Bytes& b, uint32_t v) { add(b, { int(v >> 21 & 127), int(v >> 14 & 127), int(v >> 7 & 127), int(v & 127) }); }
Bytes fake_mpeg() { Bytes b; for (int i = 0; i < 400; ++i) add(b, { 0xFF, 0xFB, 0x90, 0x00 }); return b; }
// an ID3v2 tag: frames (id, content incl. the encoding byte) then fake audio
Bytes id3v2(int ver, const std::vector<std::pair<std::string, Bytes>>& frames, uint8_t flags = 0, uint8_t fflags = 0) {
    Bytes body;
    for (auto& [id, c] : frames) {
        add(body, id);
        if (ver == 2) add(body, { int(c.size() >> 16), int(c.size() >> 8 & 255), int(c.size() & 255) });
        else if (ver == 4) syncsafe(body, uint32_t(c.size()));
        else be32(body, uint32_t(c.size()));
        if (ver > 2) add(body, { 0, fflags });
        body.insert(body.end(), c.begin(), c.end());
    }
    for (int i = 0; i < 32; ++i) body.push_back(0);   // padding
    Bytes b;
    add(b, "ID3");
    add(b, { ver, 0, flags });
    syncsafe(b, uint32_t(body.size()));
    b.insert(b.end(), body.begin(), body.end());
    Bytes a = fake_mpeg();
    b.insert(b.end(), a.begin(), a.end());
    return b;
}
Bytes text(int enc, const Bytes& t) { Bytes c{ uint8_t(enc) }; c.insert(c.end(), t.begin(), t.end()); return c; }
Bytes s(const std::string& x) { return Bytes(x.begin(), x.end()); }
Bytes id3v1(Bytes b, const std::string& title) {
    Bytes t(128, 0);
    memcpy(t.data(), "TAG", 3);
    memcpy(t.data() + 3, title.data(), std::min<size_t>(30, title.size()));
    for (size_t i = 3 + title.size(); i < 33; ++i) t[i] = ' ';
    b.insert(b.end(), t.begin(), t.end());
    return b;
}
// an Ogg stream: packets laid out in pages of at most `per_page` segments (no CRC: the reader does not check it)
Bytes ogg(const std::vector<Bytes>& packets, int per_page, uint32_t serial = 7) {
    std::vector<uint8_t> lacing;
    Bytes data;
    for (auto& p : packets) {
        size_t n = p.size();
        while (n >= 255) { lacing.push_back(255); n -= 255; }
        lacing.push_back(uint8_t(n));
        data.insert(data.end(), p.begin(), p.end());
    }
    Bytes b;
    size_t li = 0, di = 0;
    for (uint32_t page = 0; li < lacing.size(); ++page) {
        const size_t k = std::min<size_t>(per_page, lacing.size() - li);
        add(b, "OggS");
        add(b, { 0, page == 0 ? 2 : 0 });
        for (int i = 0; i < 8; ++i) b.push_back(0);
        le32(b, serial); le32(b, page); le32(b, 0);
        b.push_back(uint8_t(k));
        size_t len = 0;
        for (size_t i = 0; i < k; ++i) { b.push_back(lacing[li + i]); len += lacing[li + i]; }
        b.insert(b.end(), data.begin() + di, data.begin() + di + len);
        li += k; di += len;
    }
    return b;
}
Bytes vorbis_comments(const std::string& vendor, const std::vector<std::string>& cs) {
    Bytes b;
    le32(b, uint32_t(vendor.size())); add(b, vendor);
    le32(b, uint32_t(cs.size()));
    for (auto& c : cs) { le32(b, uint32_t(c.size())); add(b, c); }
    return b;
}
std::string t(const Bytes& b) { return music_title::tag_title(b.data(), b.size()); }
Bytes file(const std::wstring& p) {
    Bytes b;
    FILE* f = nullptr;
    if (_wfopen_s(&f, p.c_str(), L"rb") || !f) return b;
    uint8_t x[65536];
    for (size_t n; (n = fread(x, 1, sizeof x, f)) > 0;) b.insert(b.end(), x, x + n);
    fclose(f);
    return b;
}
std::wstring exe_dir() {
    wchar_t b[MAX_PATH];
    GetModuleFileNameW(nullptr, b, MAX_PATH);
    std::wstring p = b;
    return p.substr(0, p.find_last_of(L'\\'));
}
}  // namespace mtt

// The added tracks' level (music_wem::loudness / normalize): BS.1770's own reference values
void test_music_level() {
    printf("Added music: the level (BS.1770 loudness, levelled to the game's)\n");
    namespace mw = music_wem;
    auto sine = [](uint32_t rate, double amp, double secs, bool both) {
        mw::Pcm p;
        p.rate = rate; p.channels = 2;
        const size_t n = size_t(rate * secs);
        p.s.resize(n * 2);
        for (size_t i = 0; i < n; ++i) {
            const int16_t v = int16_t(std::lround(amp * 32767.0 * std::sin(2.0 * 3.14159265358979323846 * 997.0 * double(i) / rate)));
            p.s[i * 2] = v;
            p.s[i * 2 + 1] = both ? v : 0;
        }
        return p;
    };
    char b[256];
    double l = 0;
    // a 997 Hz sine at 0 dBFS: 0 LUFS on both channels, -3.01 on one (BS.1770-4, 2.10); at any rate; -6.02 dB of level = -6.02 LU
    const mw::Pcm full = sine(48000, 1.0, 5, true), one = sine(48000, 1.0, 5, false), half = sine(48000, 0.5, 5, true), cd = sine(44100, 1.0, 5, true);
    const bool a = mw::loudness(full, l) && std::fabs(l - 0.0) < 0.05;
    snprintf(b, sizeof b, "a 0 dBFS 997 Hz sine on both channels: 0.0 LUFS (%.2f)", l);
    check(a, b);
    const bool c1 = mw::loudness(one, l) && std::fabs(l + 3.01) < 0.05;
    snprintf(b, sizeof b, "the same on one channel: -3.01 LUFS (%.2f)", l);
    check(c1, b);
    const bool h = mw::loudness(half, l) && std::fabs(l + 6.02) < 0.05;
    snprintf(b, sizeof b, "at half amplitude: -6.02 LUFS (%.2f)", l);
    check(h, b);
    const bool r = mw::loudness(cd, l) && std::fabs(l - 0.0) < 0.05;
    snprintf(b, sizeof b, "at 44.1 kHz: 0.0 LUFS (%.2f)", l);
    check(r, b);
    // silence, too short: not measured, left as it is
    mw::Pcm quiet = sine(48000, 0.0, 5, true), shortp = sine(48000, 1.0, 0.3, true);
    const mw::Norm qn = mw::normalize(quiet, -16.0);
    check(!mw::loudness(quiet, l) && !qn.measured && !mw::loudness(shortp, l), "silence or under 400 ms: not measured, left as it is");
    // gated: a loud minute and a whisper: the whisper's blocks under the relative gate do not lower the measure
    {
        mw::Pcm g = sine(48000, 1.0, 10, true);
        const mw::Pcm w = sine(48000, 0.001, 10, true);
        g.s.insert(g.s.end(), w.s.begin(), w.s.end());
        const bool ok = mw::loudness(g, l) && std::fabs(l - 0.0) < 0.1;
        snprintf(b, sizeof b, "gated: 10 s at 0 LUFS then 10 s at -60 LUFS: 0.0 (%.2f)", l);
        check(ok, b);
    }
    // a loud track lowered to the target; a quiet one raised; a quiet one with a high peak raised only to -1 dBFS
    {
        mw::Pcm loud = sine(48000, 0.9, 5, true);
        const mw::Norm n = mw::normalize(loud, -18.0);
        const bool ok = n.measured && !n.capped && std::fabs(n.lufs + 0.92) < 0.05 && mw::loudness(loud, l) && std::fabs(l + 18.0) < 0.05;
        snprintf(b, sizeof b, "a loud track (-0.92 LUFS) lowered to -18: %.2f, gain %+.2f dB", l, n.gain_db);
        check(ok, b);
        mw::Pcm soft = sine(48000, 0.01, 5, true);
        const mw::Norm s = mw::normalize(soft, -18.0);
        const bool ok2 = s.measured && !s.capped && mw::loudness(soft, l) && std::fabs(l + 18.0) < 0.1;
        snprintf(b, sizeof b, "a quiet track (-40 LUFS) raised to -18: %.2f", l);
        check(ok2, b);
        mw::Pcm spiky = sine(48000, 0.01, 5, true);
        spiky.s[1000] = 16000;                                          // one -6.2 dBFS sample: 5.2 dB of room, not 22
        const mw::Norm k = mw::normalize(spiky, -18.0);
        const double pk = mw::peak_db(spiky);
        snprintf(b, sizeof b, "a quiet track with a -6.2 dBFS sample: raised less, its peak at -1 dBFS (%.2f), never clipped", pk);
        check(k.measured && k.capped && pk <= -1.0 + 0.01 && pk > -1.2, b);
        mw::Pcm over = sine(48000, 0.01, 5, true);
        over.s[1000] = 32000;                                           // its peak already over the ceiling: not raised, not lowered
        const mw::Norm o = mw::normalize(over, -18.0);
        check(o.measured && o.capped && o.gain_db == 0.0 && over.s[1000] == 32000, "a quiet track whose peak is over -1 dBFS already: left as it is");
    }
    // the typical level (median 3 s short-term loudness): a steady track's equals its integrated loudness; a track that is quiet
    // most of the time with a loud end (classical music) has its typical level at the quiet part, and is brought there
    {
        mw::Levels lv;
        const mw::Pcm steady = sine(48000, 0.5, 10, true);
        const bool s1 = mw::levels(steady, lv) && std::fabs(lv.typical - lv.integrated) < 0.05;
        snprintf(b, sizeof b, "a steady track: typical = integrated (%.2f / %.2f)", lv.typical, lv.integrated);
        check(s1, b);
        mw::Pcm dyn = sine(48000, 0.25, 30, true);                   // 30 s at -12.04 LUFS
        const mw::Pcm end = sine(48000, 1.0, 10, true);              // then 10 s at 0
        dyn.s.insert(dyn.s.end(), end.s.begin(), end.s.end());
        const bool d1 = mw::levels(dyn, lv) && std::fabs(lv.typical + 12.04) < 0.1 && lv.integrated > -6.0 && lv.integrated < -4.5;
        snprintf(b, sizeof b, "30 s at -12 then 10 s at 0: typical -12.04 (%.2f), integrated about -5.3 (%.2f)", lv.typical, lv.integrated);
        check(d1, b);
        const mw::Norm dn = mw::normalize(dyn, -18.0);
        mw::Levels after;
        const bool d2 = dn.measured && !dn.capped && std::fabs(dn.typical + 12.04) < 0.1 && mw::levels(dyn, after) && std::fabs(after.typical + 18.0) < 0.1;
        snprintf(b, sizeof b, "that track brought to -18 by its typical level: %.2f (gain %+.2f dB, integrated now %.2f)", after.typical, dn.gain_db, after.integrated);
        check(d2, b);
        const mw::Pcm two = sine(48000, 0.5, 2, true);              // under 3 s: no short-term value, its integrated loudness
        const bool t1 = mw::levels(two, lv) && lv.typical == lv.integrated;
        snprintf(b, sizeof b, "a track under 3 s: typical = integrated (%.2f)", lv.typical);
        check(t1, b);
    }
}

void test_music_titles() {
    using namespace mtt;
    printf("Added music: titles (tags, ordering prefix) and order\n");
    char b[512];
    auto eq = [&](const std::string& got, const std::string& want, const char* what) {
        snprintf(b, sizeof b, "%s: \"%s\"%s%s%s", what, got.c_str(), got == want ? "" : " (expected \"", got == want ? "" : want.c_str(), got == want ? "" : "\")");
        check(got == want, b);
    };
    // ID3v2
    const std::string uni = "\xC3\x9C" "n\xC3\xAF" "code T\xC3\xAF" "tle \xE2\x9C\x93";          // "Ünïcode Tïtle ✓"
    eq(t(id3v2(3, { { "TPE1", text(0, s("Artist")) }, { "TIT2", text(0, s("Caf\xE9 Latin-1")) } })), "Caf\xC3\xA9 Latin-1", "ID3v2.3 Latin-1 after another frame");
    eq(t(id3v2(3, { { "TIT2", text(1, { 0xFF, 0xFE, 'A', 0, 0xE9, 0, 0x13, 0x27, 0, 0 }) } })), "A\xC3\xA9\xE2\x9C\x93", "ID3v2.3 UTF-16 LE BOM");
    eq(t(id3v2(3, { { "TIT2", text(1, { 0xFE, 0xFF, 0, 'A', 0, 0xE9, 0x27, 0x13 }) } })), "A\xC3\xA9\xE2\x9C\x93", "ID3v2.3 UTF-16 BE BOM");
    eq(t(id3v2(3, { { "TIT2", text(1, { 0xFF, 0xFE, 0x3D, 0xD8, 0x00, 0xDE }) } })), "\xF0\x9F\x98\x80", "ID3v2.3 UTF-16 surrogate pair");
    eq(t(id3v2(4, { { "TIT2", text(2, { 0, 'B', 0, 'E' }) } })), "BE", "ID3v2.4 UTF-16BE without BOM");
    eq(t(id3v2(4, { { "TIT2", text(3, s(uni)) } })), uni, "ID3v2.4 UTF-8");
    eq(t(id3v2(4, { { "TIT2", text(3, s("\xEF\xBB\xBFWith BOM")) } })), "With BOM", "ID3v2.4 UTF-8 with its BOM");
    eq(t(id3v2(4, { { "TIT2", text(3, s(std::string("First\0Second", 12))) } })), "First", "ID3v2.4 several values: the first");
    eq(t(id3v2(2, { { "TT2", text(0, s("Version 2.2")) } })), "Version 2.2", "ID3v2.2 TT2");
    {   // 2.4 frame flags: unsynchronised + data length indicator (an 0xFF 0x00 in the text)
        Bytes c = { 0, 0, 0, 6, 0 };
        add(c, { 0xFF, 0x00 });
        add(c, "yA");
        eq(t(id3v2(4, { { "TIT2", c } }, 0, 0x03)), "\xC3\xBFyA", "ID3v2.4 frame unsynchronised with a data length");
    }
    eq(t(id3v1(id3v2(3, { { "TIT2", text(0, s("   ")) } }), "From v1")), "From v1", "ID3v2 blank title: ID3v1's");
    eq(t(id3v1(id3v2(3, { { "TPE1", text(0, s("Artist only")) } }), "V1 title")), "V1 title", "ID3v2 without a title: ID3v1's");
    eq(t(id3v1(fake_mpeg(), "Only v1")), "Only v1", "ID3v1 alone");
    eq(t(id3v1(fake_mpeg(), "")), "", "ID3v1 empty: no title");
    eq(t(fake_mpeg()), "", "no tag");
    // Ogg Vorbis: the comment packet across pages
    {
        Bytes ident = { 1 }; add(ident, "vorbis"); for (int i = 0; i < 23; ++i) ident.push_back(0);
        Bytes com = { 3 }; add(com, "vorbis");
        Bytes vc = vorbis_comments(std::string(70000, 'v'), { "ARTIST=x", "Title=  Long Vendor Ogg  ", "TITLE=second" });
        com.insert(com.end(), vc.begin(), vc.end());
        com.push_back(1);
        Bytes setup = { 5 }; add(setup, "vorbis");
        eq(t(ogg({ ident, com, setup }, 40)), "Long Vendor Ogg", "Ogg: comment packet over 7 pages, Title= any case, the first");
        Bytes com2 = { 3 }; add(com2, "vorbis");
        Bytes vc2 = vorbis_comments("v", { "TITLE=", "TITLE= ", "ALBUM=a" });
        com2.insert(com2.end(), vc2.begin(), vc2.end());
        eq(t(ogg({ ident, com2, setup }, 255)), "", "Ogg: blank titles: none");
    }
    // FLAC: VORBIS_COMMENT after STREAMINFO and PADDING
    {
        Bytes f; add(f, "fLaC");
        add(f, { 0, 0, 0, 34 }); for (int i = 0; i < 34; ++i) f.push_back(0);
        add(f, { 1, 0, 0, 8 }); for (int i = 0; i < 8; ++i) f.push_back(0);
        Bytes vc = vorbis_comments("reference libFLAC", { "title=" + uni });
        add(f, { 0x84, 0, int(vc.size() >> 8), int(vc.size() & 255) });
        f.insert(f.end(), vc.begin(), vc.end());
        eq(t(f), uni, "FLAC: VORBIS_COMMENT block, UTF-8");
    }
    // WAV: LIST/INFO after the data chunk, an odd-sized chunk before it
    {
        Bytes w; add(w, "RIFF"); le32(w, 0); add(w, "WAVE");
        add(w, "fmt "); le32(w, 16); for (int i = 0; i < 16; ++i) w.push_back(0);
        add(w, "data"); le32(w, 3); add(w, { 1, 2, 3, 0 });
        Bytes info; add(info, "INFO"); add(info, "ISFT"); le32(info, 3); add(info, { 'x', 'y', 0, 0 }); add(info, "INAM"); le32(info, 9); add(info, "Wav name"); add(info, { 0, 0 });
        add(w, "LIST"); le32(w, uint32_t(info.size())); w.insert(w.end(), info.begin(), info.end());
        eq(t(w), "Wav name", "WAV: LIST/INFO/INAM after data, odd chunk padded");
    }
    // real files written by ffmpeg (stages\tools\testdata\music_tags)
    const std::wstring td = exe_dir() + L"\\..\\stages\\tools\\testdata\\music_tags\\";
    eq(t(file(td + L"t24.mp3")), uni + " (ID3v2.4)", "ffmpeg MP3, ID3v2.4");
    eq(t(file(td + L"t23.mp3")), uni + " (ID3v2.3)", "ffmpeg MP3, ID3v2.3 (UTF-16)");
    eq(t(file(td + L"blank.mp3")), "", "ffmpeg MP3, blank title");
    eq(t(file(td + L"none.mp3")), "", "ffmpeg MP3, no tag");
    eq(t(file(td + L"t.ogg")), "Ogg T\xC3\xAF" "tle", "ffmpeg Ogg Vorbis");
    eq(t(file(td + L"t.flac")), "Flac T\xC3\xAF" "tle", "ffmpeg FLAC");
    eq(t(file(td + L"t.wav")), "Wav Title", "ffmpeg WAV");
    {   // every truncation of every file: no crash, no read past the end
        size_t runs = 0;
        for (auto n : { L"t24.mp3", L"t23.mp3", L"t.ogg", L"t.flac", L"t.wav" }) {
            const Bytes f = file(td + n);
            for (size_t k = 0; k <= f.size(); ++k) { Bytes c(f.begin(), f.begin() + k); t(c); ++runs; }
        }
        snprintf(b, sizeof b, "%zu truncated files read without a fault", runs);
        check(runs > 20000, b);
    }
    // the ordering prefix
    struct P { const char* in; const char* out; };
    for (auto& p : { P{ "123.music name", "music name" }, P{ "01 - Ludwig van Beethoven - Symphony", "Ludwig van Beethoven - Symphony" },
                     P{ "07-Song", "Song" }, P{ "07_Song", "Song" }, P{ "3) Song", "Song" }, P{ "3 ) Song", "Song" }, P{ "12 . Song", "Song" },
                     P{ "007 -Song", "Song" }, P{ "99 Luftballons", "99 Luftballons" }, P{ "1999", "1999" }, P{ "01 - ", "01 - " }, P{ "01.", "01." },
                     P{ "1.5 Remix", "1.5 Remix" }, P{ "Song 01", "Song 01" }, P{ "-01 Song", "-01 Song" }, P{ "2-4-6-8 Motorway", "2-4-6-8 Motorway" }, P{ "01 - 99 Luftballons", "99 Luftballons" },
                     P{ "1.Song.v2", "Song.v2" }, P{ "", "" } })
        eq(music_title::cut_order_prefix(p.in), p.out, (std::string("prefix: \"") + p.in + "\"").c_str());
    bool ft = true;
    eq(music_title::title_of(nullptr, 0, "05 - Name", &ft), "Name", "title_of without a tag: the name, prefix cut");
    check(!ft, "title_of: from_tag false");
    // the order
    std::vector<std::string> v = { "10 - j.mp3", "2 - b.mp3", "Zed.mp3", "1 - a.mp3", "02 - c.mp3", "alpha.mp3", "b10.mp3", "B2.mp3", "100.x.mp3" };
    std::sort(v.begin(), v.end(), music_title::natural_less);
    std::string got;
    for (auto& x : v) got += x + " | ";
    eq(got, "1 - a.mp3 | 02 - c.mp3 | 2 - b.mp3 | 10 - j.mp3 | 100.x.mp3 | alpha.mp3 | B2.mp3 | b10.mp3 | Zed.mp3 | ", "natural order");
    check(!music_title::natural_less("a", "a") && music_title::natural_less("01", "1") != music_title::natural_less("1", "01"), "natural order: strict and total");
}

// ---- Added music: the audio identity (tags left out) and the numbers kept across renames, moves and the 1.52.2 heal ----
void test_music_numbers() {
    using namespace mtt;
    namespace mn = music_numbers;
    printf("Added music: audio identity and numbers (renames, moves, heal)\n");
    auto dg = [](const Bytes& b) { return music_title::audio_digest(b.data(), b.size()); };
    {   // a tag edit keeps the digest, other audio changes it
        Bytes a = fake_mpeg(), other = fake_mpeg();
        other[100] ^= 1;
        const std::string base = dg(a);
        check(dg(id3v2(3, { { "TIT2", text(0, s("Title one")) } })) == dg(id3v2(4, { { "TIT2", text(3, s("A much longer other title")) }, { "TPE1", text(0, s("x")) } })) &&
              dg(id3v2(3, { { "TIT2", text(0, s("T")) } })) == base && dg(id3v1(a, "v1")) == base && dg(id3v1(id3v2(3, { { "TIT2", text(0, s("T")) } }), "v1")) == base &&
              dg(other) != base, "MP3: ID3v2 / ID3v1 edits keep the audio digest, an audio byte changes it");
        Bytes ident = { 1 }; add(ident, "vorbis"); for (int i = 0; i < 23; ++i) ident.push_back(0);
        Bytes setup = { 5 }; add(setup, "vorbis"); for (int i = 0; i < 300; ++i) setup.push_back(uint8_t(i));
        auto com = [](const std::string& title) {
            Bytes c = { 3 }; add(c, "vorbis");
            Bytes v = vorbis_comments("enc", { "TITLE=" + title });
            c.insert(c.end(), v.begin(), v.end()); c.push_back(1);
            return c;
        };
        // the headers on their pages, the audio packets after (as Vorbis lays them out); the page numbers differ between the two
        auto stream = [&](const std::string& title, int header_pages, bool flip) {
            Bytes h = ogg({ ident, com(title), setup }, header_pages);
            std::vector<Bytes> audio;
            for (int k = 0; k < 20; ++k) { Bytes x(200 + k); for (size_t i = 0; i < x.size(); ++i) x[i] = uint8_t(i * 7 + k + (flip && k == 9)); audio.push_back(x); }
            Bytes a2 = ogg(audio, 9);
            h.insert(h.end(), a2.begin(), a2.end());
            return h;
        };
        check(dg(stream("short", 255, false)) == dg(stream(std::string(2000, 'L'), 3, false)) && dg(stream("short", 255, false)) != dg(stream("short", 255, true)),
              "Ogg: a comment edit (headers repaginated) keeps the digest, an audio byte changes it");
        auto flac = [&](const std::string& title, int audio_byte) {
            Bytes f; add(f, "fLaC");
            add(f, { 0, 0, 0, 34 }); for (int i = 0; i < 34; ++i) f.push_back(0);
            Bytes vc = vorbis_comments("libFLAC", { "TITLE=" + title });
            add(f, { 0x84, 0, int(vc.size() >> 8), int(vc.size() & 255) });
            f.insert(f.end(), vc.begin(), vc.end());
            add(f, { 0xFF, 0xF8, audio_byte, 1, 2, 3 });
            return f;
        };
        check(dg(flac("a", 9)) == dg(flac("another title", 9)) && dg(flac("a", 9)) != dg(flac("a", 10)), "FLAC: a comment edit keeps the digest, audio changes it");
        auto wav = [&](const std::string& title, int sample) {
            Bytes w; add(w, "RIFF"); le32(w, 0); add(w, "WAVE");
            add(w, "fmt "); le32(w, 16); for (int i = 0; i < 16; ++i) w.push_back(0);
            Bytes info; add(info, "INFO"); add(info, "INAM"); le32(info, uint32_t(title.size() + 1)); add(info, title); info.push_back(0);
            if (info.size() & 1) info.push_back(0);
            add(w, "LIST"); le32(w, uint32_t(info.size())); w.insert(w.end(), info.begin(), info.end());
            add(w, "data"); le32(w, 4); add(w, { sample, 2, 3, 4 });
            return w;
        };
        check(dg(wav("a", 1)) == dg(wav("other title", 1)) && dg(wav("a", 1)) != dg(wav("a", 5)), "WAV: an INFO edit keeps the digest, audio changes it");
        size_t runs = 0;
        const std::wstring td = exe_dir() + L"\\..\\stages\\tools\\testdata\\music_tags\\";
        for (auto n : { L"t24.mp3", L"t23.mp3", L"t.ogg", L"t.flac", L"t.wav" }) {
            const Bytes f = file(td + n);
            for (size_t k = 0; k <= f.size(); ++k) { Bytes c(f.begin(), f.begin() + k); dg(c); ++runs; }
        }
        char b[128];
        snprintf(b, sizeof b, "audio digest of %zu truncated files without a fault", runs);
        check(runs > 20000, b);
    }

    // the numbering, on made-up libraries
    struct Lib { std::vector<mn::Folder> folders; std::vector<mn::Track> tracks; };
    auto lib = [](std::initializer_list<std::pair<const char*, const char*>> files) {   // (path, audio)
        Lib l;
        std::set<std::string> fk = { "" };
        for (auto& [path, audio] : files) {
            mn::Track t;
            t.key = path; for (auto& ch : t.key) ch = char(tolower((unsigned char)ch)); t.folder = mn::folder_of(t.key); t.audio = audio; t.title = path;
            t.mod = t.key.rfind("mod:", 0) == 0;
            l.tracks.push_back(t);
            fk.insert(t.folder);
        }
        for (auto& k : fk) l.folders.push_back({ k, k.empty() ? "Wael3rd" : k, 0 });
        auto name = [](const mn::Track& t) { return t.mod ? t.key.substr(4) : mn::file_of(t.key); };   // the loader's order: the file / archive name
        std::stable_sort(l.tracks.begin(), l.tracks.end(), [&](const mn::Track& a, const mn::Track& b) { return music_title::natural_less(name(a), name(b)); });
        return l;
    };
    std::vector<std::string> log;
    auto run = [&](mn::Registry& reg, Lib l) {
        log.clear();
        mn::assign(reg, l.folders, l.tracks, {}, {}, log);
        std::map<std::string, uint32_t> out;
        for (auto& t : l.tracks) out[t.key] = t.id;
        for (auto& f : l.folders) out["#" + f.key] = f.id;
        return out;
    };
    auto entry = [](const mn::Registry& r, uint32_t id) { for (auto& t : r.tracks) if (t.id == id) return t; return mn::RegTrack{}; };
    char b[256];
    {
        mn::Registry reg;
        auto a = run(reg, lib({ { "album/01 - one.mp3", "A1" }, { "album/02 - two.mp3", "A2" }, { "single.ogg", "S" }, { "mod:elena.7z", "" } }));
        check(a["album/01 - one.mp3"] == 70901001 && a["album/02 - two.mp3"] == 70901002 && a["mod:elena.7z"] == 70900001 && a["single.ogg"] == 70900002 && a["#album"] == 901,
              "first start: numbers in file name order, folder series 901");
        // a file renamed (its ordering number changed), a top-level file renamed, the folder renamed, a title edited
        auto c = run(reg, lib({ { "the album/1.one.mp3", "A1" }, { "the album/02 - two.mp3", "A2" }, { "Single (remaster).ogg", "S" }, { "mod:elena.7z", "" } }));
        check(c["the album/1.one.mp3"] == 70901001 && c["the album/02 - two.mp3"] == 70901002 && c["single (remaster).ogg"] == 70900002 && c["mod:elena.7z"] == 70900001,
              "renamed files and a renamed folder: every number kept");
        check(c["#the album"] == 901 && reg.series.size() == 2 && mn::plays(reg, 70901001) == 70901001, "the renamed folder keeps its series number, no other series left");
        snprintf(b, sizeof b, "one log line per moved track (%zu lines)", log.size());
        check(log.size() == 4, b);
        // a file moved to another folder: a new number in that series, the old number its alias
        auto d = run(reg, lib({ { "the album/1.one.mp3", "A1" }, { "other/02 - two.mp3", "A2" }, { "Single (remaster).ogg", "S" }, { "mod:elena.7z", "" } }));
        const uint32_t moved = d["other/02 - two.mp3"];
        check(moved / 1000 % 10000 == d["#other"] && d["#other"] == 902 && entry(reg, 70901002).alias == moved && mn::plays(reg, 70901002) == moved,
              "a file moved to another folder: a number of its new series, the old number plays it");
        // two files with the same audio, one entry gone: the same folder first, then the lowest number; the other gets a new number
        auto e = run(reg, lib({ { "the album/1.one.mp3", "A1" }, { "the album/2.two again.mp3", "A2" }, { "the album/3.two copy.mp3", "A2" },
                                { "Single (remaster).ogg", "S" }, { "mod:elena.7z", "" } }));
        check(e["the album/2.two again.mp3"] == 70901003 && e["the album/3.two copy.mp3"] == 70901004 && mn::plays(reg, moved) == 70901003 &&
              mn::plays(reg, 70901002) == 70901003, "the same audio twice, moved back: the first in name order takes it (new number, the old ones play it), the copy a new number");
    }
    {   // a file replaced by another under the same name: the name keeps its number
        mn::Registry reg;
        run(reg, lib({ { "a/song.mp3", "X" } }));
        auto r = run(reg, lib({ { "a/song.mp3", "Y" } }));
        check(r["a/song.mp3"] == 70901001 && entry(reg, 70901001).audio == "Y" && log.size() == 1, "same name, other audio: the number kept (said in the log)");
        // a renamed file AND another file now under its old name: the name wins, the renamed one takes nothing it does not own
        auto q = run(reg, lib({ { "a/song.mp3", "Z" }, { "a/song (old).mp3", "Y" } }));
        check(q["a/song.mp3"] == 70901001 && q["a/song (old).mp3"] == 70901002, "the old name taken by another file: the name keeps the number, the renamed file a new one");
    }
    {   // a series folder split in two: the folder that keeps its name keeps the series; the moved files: new numbers, old ones aliased
        mn::Registry reg;
        run(reg, lib({ { "box/1.a.mp3", "A" }, { "box/2.b.mp3", "B" }, { "box/3.c.mp3", "C" } }));
        auto r = run(reg, lib({ { "box/1.a.mp3", "A" }, { "box 2/2.b.mp3", "B" }, { "box 2/3.c.mp3", "C" } }));
        check(r["#box"] == 901 && r["#box 2"] == 902 && r["box 2/2.b.mp3"] == 70902001 && mn::plays(reg, 70901002) == 70902001 && mn::plays(reg, 70901003) == 70902002,
              "a folder split in two: the original keeps 901, the new folder 902, the old numbers play the moved tracks");
        // the whole folder renamed in two halves: the half with more tracks keeps the series
        mn::Registry reg2;
        run(reg2, lib({ { "box/1.a.mp3", "A" }, { "box/2.b.mp3", "B" }, { "box/3.c.mp3", "C" } }));
        auto r2 = run(reg2, lib({ { "half one/1.a.mp3", "A" }, { "half two/2.b.mp3", "B" }, { "half two/3.c.mp3", "C" } }));
        check(r2["#half two"] == 901 && r2["half two/2.b.mp3"] == 70901002 && r2["#half one"] == 902 && mn::plays(reg2, 70901001) == r2["half one/1.a.mp3"],
              "a folder renamed into two: the bigger half keeps the series and its numbers");
    }
    {   // a file deleted: its number stays, plays the fallback (0)
        mn::Registry reg;
        run(reg, lib({ { "x.mp3", "X" }, { "y.mp3", "Y" } }));
        run(reg, lib({ { "y.mp3", "Y" } }));
        check(mn::plays(reg, 70900001) == 0 && mn::plays(reg, 70900002) == 70900002, "a deleted file: its number kept, playing the fallback");
        auto back = run(reg, lib({ { "x again.mp3", "X" }, { "y.mp3", "Y" } }));
        check(back["x again.mp3"] == 70900001, "the deleted file back under another name: its number again");
    }
    {   // the 1.52.2 heal: Wael's registry shape (no audio recorded; a renamed folder got 903 and new numbers)
        mn::Registry reg;
        reg.series = { { "", "Wael3rd", 900 }, { "classique", "Classique", 901 }, { "test folder", "Test Folder", 902 }, { "top 10", "Top 10", 903 } };
        for (int i = 1; i <= 3; ++i) {
            const std::string f = "0" + std::to_string(i) + " - piece " + std::to_string(i) + ".ogg";
            reg.tracks.push_back({ "classique/" + f, "", "", 70901000u + i, 901 });
            reg.tracks.push_back({ "top 10/" + f, "", "", 70903000u + i, 903 });
        }
        reg.tracks.push_back({ "test folder/mountain king (first minute).mp3", "", "", 70902001, 902 });
        reg.tracks.push_back({ "test folder/mountain king.mp3", "", "", 70902002, 902 });
        auto r = run(reg, lib({ { "top 10/01 - piece 1.ogg", "P1" }, { "top 10/02 - piece 2.ogg", "P2" }, { "top 10/03 - piece 3.ogg", "P3" },
                                { "test folder/mountain king.mp3", "MK" } }));
        check(r["top 10/01 - piece 1.ogg"] == 70901001 && r["top 10/03 - piece 3.ogg"] == 70901003 && r["#top 10"] == 901, "heal: the renamed folder's tracks take 901's numbers back");
        check(mn::plays(reg, 70903001) == 70901001 && mn::plays(reg, 70903003) == 70901003 && std::none_of(reg.series.begin(), reg.series.end(), [](const mn::RegSeries& s) { return s.id == 903; }),
              "heal: 70903xxx play the same tracks (aliases), series 903 gone");
        check(r["test folder/mountain king.mp3"] == 70902002 && mn::plays(reg, 70902001) == 0,
              "heal: a 1.52.2 rename to another name (no audio recorded) cannot be matched: 70902002 stays, 70902001 the fallback");
        auto again = run(reg, lib({ { "top 10/01 - piece 1.ogg", "P1" }, { "top 10/02 - piece 2.ogg", "P2" }, { "top 10/03 - piece 3.ogg", "P3" },
                                    { "test folder/mountain king.mp3", "MK" } }));
        check(again["top 10/02 - piece 2.ogg"] == 70901002 && log.empty(), "heal: the next start changes nothing");
    }
}

// ---- A stage mod's music options (11/12): tracks of the music list, no looks (stage_classify stage_music_only, music_bank) ----
namespace smt {
using Bytes = std::vector<uint8_t>;
void le16(Bytes& b, uint16_t v) { b.push_back(uint8_t(v)); b.push_back(uint8_t(v >> 8)); }
void le32(Bytes& b, uint32_t v) { for (int k = 0; k < 4; ++k) b.push_back(uint8_t(v >> (8 * k))); }
// A Wwise Vorbis media as the game's and the stage mods' are laid out: fmt 0xFFFF of 0x42 bytes, a seek table, the setup packet,
// then `packets` audio packets of `size` bytes each (2-byte sizes), `samples` samples at 48 kHz
Bytes vorbis(uint32_t samples, int packets, uint16_t size, uint8_t fill, uint16_t tag = 0xFFFF) {
    Bytes fmt;
    le16(fmt, tag); le16(fmt, 2); le32(fmt, 48000); le32(fmt, 0); le16(fmt, 0); le16(fmt, 0); le16(fmt, 0x30); le16(fmt, 0); le32(fmt, 3);
    fmt.resize(0x42, 0);
    const uint32_t seek = 16, setup = 30;
    memcpy(&fmt[0x18], &samples, 4); memcpy(&fmt[0x28], &seek, 4);
    const uint32_t first = seek + 2 + setup;
    memcpy(&fmt[0x2C], &first, 4);
    Bytes data(seek, 0xEE);
    le16(data, uint16_t(setup)); data.insert(data.end(), setup, 0x55);
    for (int i = 0; i < packets; ++i) { le16(data, size); data.insert(data.end(), size, uint8_t(fill + i)); }
    Bytes w;
    for (char c : std::string("RIFF")) w.push_back(uint8_t(c));
    le32(w, uint32_t(4 + 8 + fmt.size() + 8 + data.size()));
    for (char c : std::string("WAVEfmt ")) w.push_back(uint8_t(c));
    le32(w, uint32_t(fmt.size())); w.insert(w.end(), fmt.begin(), fmt.end());
    for (char c : std::string("data")) w.push_back(uint8_t(c));
    le32(w, uint32_t(data.size())); w.insert(w.end(), data.begin(), data.end());
    return w;
}
// A bank holding one MusicTrack (v135, as music_bank::read_track reads it) playing these media
Bytes bank(const std::vector<uint32_t>& media) {
    Bytes t;
    le32(t, 321813614); t.push_back(0);
    le32(t, uint32_t(media.size()));
    for (uint32_t m : media) { le32(t, music_bank::kPluginVorbis); t.push_back(2); le32(t, m); le32(t, 0); t.push_back(0); }
    le32(t, 0); le32(t, 0);                                             // no clip, no automation
    t.push_back(0); t.push_back(0); t.push_back(0); le32(t, 0); le32(t, 776427); t.push_back(0);   // NodeBase: fx, bus, parent
    t.push_back(0); t.push_back(0); t.push_back(0); t.push_back(0); le32(t, 0);                   // props, ranged, positioning, aux, reflections
    t.push_back(0); t.push_back(0); le16(t, 0); t.push_back(0); t.push_back(0);                   // advanced settings
    t.push_back(0); t.push_back(0); le16(t, 0);                                                   // states, RTPC
    t.push_back(0); le32(t, 0);                                                                   // track type, look-ahead
    Bytes b;
    for (char c : std::string("BKHD")) b.push_back(uint8_t(c));
    le32(b, 8); le32(b, 135); le32(b, 3585720995u);
    for (char c : std::string("HIRC")) b.push_back(uint8_t(c));
    le32(b, uint32_t(4 + 1 + 4 + t.size())); le32(b, 1); b.push_back(music_bank::kMusicTrack); le32(b, uint32_t(t.size()));
    b.insert(b.end(), t.begin(), t.end());
    return b;
}
Bytes package(const std::vector<std::pair<uint32_t, Bytes>>& media) {
    Bytes head, full;
    music_bank::spck(media, head, full);
    return full;
}
}  // namespace smt

void test_stage_music() {
    using namespace smt;
    printf("A stage mod's music options: tracks of the music list (11/12)\n");
    // which options are music only: the stage files of Moonlit Wilderness', SOTN Bloodlines' and SiRN Training Room's options
    const std::string w = "natives/stm/product/sound/wwise/", s = "natives/stm/streaming/product/sound/wwise/";
    const std::vector<std::string> moonlit = { w + "bgm_battle_ess0000_00.sbnk.1.x64", w + "bgm_battle_ess0000_00.spck.1.x64",
                                               s + "bgm_battle_ess0000_00.spck.1.x64" };
    check(stage_music_only(moonlit), "Moonlit / SOTN's music option (the Training Room's battle music bank, its packages): music only");
    check(stage_music_only({ "natives/stm/product/sound/resource/snd_container/cnt_bgm/snd_cnt_bgm_battle_ess0000_00.user.2" }),
          "SiRN's music option (the battle music container alone): music only");
    check(stage_music_only({ "natives/stm/product/sound/resource/snd_eventlist/el_bgm/snd_bgm_battle_ess0000_00.user.2",
                             "natives/stm/product/sound/resource/snd_package/pac_bgm/snd_pac_bgm_battle_ess0000_00.user.2",
                             "natives/stm/product/sound/sound_prefab/snd_prefab_bgm/bgm_ess0000.pfb.17" }),
          "an event list, a package and a prefab of the music: music only");
    check(!stage_music_only({ "natives/stm/product/sound/sound_scene/wtc/wtc0404/wtc0404_bgm.scn.20" }),
          "a sound scene (SiRN's own wtc0404_bgm.scn): not music only");
    check(!stage_music_only({ w + "se_ess0000_00.sbnk.1.x64" }), "a stage's sound effects bank: not music only");
    std::vector<std::string> main_opt = moonlit;
    main_opt.push_back("natives/stm/product/environment/stage/scene/ess/ess0000_00/ess0000_00_env.scn.20");
    check(!stage_music_only(main_opt), "the main option (the stage and its music): not music only, its music stays with it");
    check(!stage_music_only({}), "no stage file: not music only");

    // the one song: Moonlit's 8 media ids all hold the same Wwise Vorbis song
    const Bytes song = vorbis(48000 * 4, 100, 120, 1), other = vorbis(48000 * 3, 80, 100, 7);
    const std::vector<uint32_t> ids = { 214409611, 406211074, 773482851 };
    Bytes out;
    std::string why;
    bool ok = music_bank::stage_song(bank(ids), package({ { ids[0], song }, { ids[1], song }, { ids[2], song } }), out, why);
    check(ok && out == song, "3 media ids, one song (the same bytes): that song, as it is");
    ok = music_bank::stage_song(bank(ids), package({ { ids[0], song }, { ids[1], other }, { ids[2], song } }), out, why);
    check(!ok && out.empty() && why.find("in pieces") != std::string::npos, ("media of different contents (a dynamic music): refused, \"" + why + "\"").c_str());
    ok = music_bank::stage_song(bank({ 1, 2 }), package({ { ids[0], song } }), out, why);
    check(!ok && why.find("plays none") != std::string::npos, "a bank playing none of the package's media: refused");
    ok = music_bank::stage_song(bank(ids), package({ { ids[0], vorbis(48000, 10, 50, 1, 0x0002) } }), out, why);
    check(!ok && why.find("ADPCM") != std::string::npos, ("a Wwise ADPCM media: refused (not carried), \"" + why + "\"").c_str());
    Bytes cut = song;                                                   // the last packet's size made to run past the end of data
    const size_t last = cut.size() - (2 + 120);
    cut[last] = 0xFF; cut[last + 1] = 0x7F;
    ok = music_bank::stage_song(bank(ids), package({ { ids[0], cut } }), out, why);
    check(!ok && why.find("packets") != std::string::npos, "a song whose packets do not end at the end of its data: refused");
    ok = music_bank::stage_song(Bytes{ 1, 2, 3 }, package({ { ids[0], song } }), out, why);
    check(!ok && why.find("bank") != std::string::npos, "an unreadable bank: refused");

    // its prefetch: the head up to a packet boundary at least 0.5 s of audio past the first audio packet
    music_bank::Vorbis v;
    check(music_bank::vorbis_layout(song, v) && v.samples == 48000u * 4 && v.channels == 2 && v.rate == 48000, "its layout read (4 s, stereo, 48 kHz)");
    const size_t pre = music_bank::vorbis_prefetch(song, v, 500.0);
    const size_t per_packet = 2 + 120, want = v.audio + size_t(double(v.data_end - v.audio) / 4000.0 * 500.0);
    check(pre >= want && pre < want + per_packet && (pre - v.audio) % per_packet == 0, "prefetch: on a packet boundary, the first one at 0.5 s or past");
    check(music_bank::vorbis_prefetch(song, v, 1e9) == v.data_end, "prefetch longer than the song: the whole media");
}

// ---- Added music (music_slots): the loader's build on a scratch game folder, read back and checked structure by structure ----
//   stagetest --music <game dir> <work dir> [<extra source>...]
// The game's files come from <game dir>\re_chunk_000.pak (read only). <work dir>\game gets reframework\music_mods with the test
// tones of stages\tools\testdata\music (an MP3, an Ogg, a FLAC; a folder "Test Series" with a 5.1 WAV and its cover) and the
// extra sources (a music mod's archive or folder). Three builds: the first converts, the second must take everything from the
// cache and write the same pak, the third runs with one file removed (its number must then play the game's main theme).
namespace mt {

std::wstring exe_dir() {
    wchar_t b[MAX_PATH];
    GetModuleFileNameW(nullptr, b, MAX_PATH);
    std::wstring p = b;
    return p.substr(0, p.find_last_of(L'\\'));
}
void copy_tree(const std::wstring& from, const std::wstring& to) {
    CreateDirectoryW(to.c_str(), nullptr);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((from + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        const std::wstring n = fd.cFileName;
        if (n == L"." || n == L"..") continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) copy_tree(from + L"\\" + n, to + L"\\" + n);
        else CopyFileW((from + L"\\" + n).c_str(), (to + L"\\" + n).c_str(), FALSE);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}
bool read(PakReader& p, const std::string& path, std::vector<uint8_t>& out) {
    const PakEntry* e = p.find(pak_path_hash(std::string_view(path)));
    if (!e) return false;
    out = p.read(*e);
    return !out.empty();
}
struct Reg { uint32_t id, series, alias; std::string title, key, audio; };
std::vector<Reg> registry(const std::wstring& data_dir) {
    std::vector<Reg> out;
    FILE* f = nullptr;
    if (_wfopen_s(&f, (data_dir + L"\\registry.json").c_str(), L"rb") || !f) return out;
    char line[4096];
    while (fgets(line, sizeof line, f)) {
        std::string l = line;
        if (l.find("\"kind\": \"track\"") == std::string::npos) continue;
        Reg r{};
        size_t i = l.find("\"id\": ");
        r.id = uint32_t(strtoul(l.c_str() + i + 6, nullptr, 10));
        i = l.find("\"series\": ");
        r.series = uint32_t(strtoul(l.c_str() + i + 10, nullptr, 10));
        i = l.find("\"alias\": ");
        r.alias = i == std::string::npos ? 0 : uint32_t(strtoul(l.c_str() + i + 9, nullptr, 10));
        auto str = [&](const char* field) {   // a string field, its JSON escapes \" and \\ undone (what save_registry writes for these)
            std::string u;
            size_t k = l.find(std::string("\"") + field + "\": \"");
            if (k == std::string::npos) return u;
            for (k += strlen(field) + 5; k < l.size() && l[k] != '"'; ++k) u += l[k] == '\\' && k + 1 < l.size() ? l[++k] : l[k];
            return u;
        };
        r.title = str("title");
        r.key = str("key");
        r.audio = str("audio");
        out.push_back(r);
    }
    fclose(f);
    return out;
}

struct Run { music_slots::Result res; std::wstring pak; bool built = false; };
Run build_once(const std::wstring& game, PakReader& base, const std::wstring& pak) {
    Run r;
    r.pak = pak;
    const music_slots::Scan s = music_slots::scan(game);
    PakWriter w;
    auto unpack = [&](const music_slots::Source& src, std::wstring& out) {
        out = game + L"\\reframework\\music_mods\\.cache\\" + src.name;
        CreateDirectoryW((game + L"\\reframework\\music_mods\\.cache").c_str(), nullptr);
        CreateDirectoryW(out.c_str(), nullptr);
        const ArchiveResult a = archive_extract(src.path, out, [](const std::wstring& e) {
            std::wstring l = e;
            for (auto& c : l) c = (wchar_t)towlower(c);
            return l.find(L"natives/") != std::wstring::npos || l.size() > 4 && l.substr(l.size() - 4) == L".ini";
        });
        return a.ok;
    };
    r.built = music_slots::build(s, w, base, unpack, r.res);
    if (r.built) w.write(narrow(pak).c_str());
    return r;
}

// Every structure of the pak, against the registry and the game's ids
void verify(const std::wstring& pak, const std::wstring& data_dir, PakReader& base, const std::vector<uint32_t>& removed) {
    PakReader p;
    check(p.open(narrow(pak).c_str()), "the pak opens");
    const std::vector<Reg> reg = registry(data_dir);
    std::set<uint32_t> taken;
    {
        std::vector<uint8_t> d;
        FILE* f = nullptr;
        if (!_wfopen_s(&f, (data_dir + L"\\game_ids.bin").c_str(), L"rb") && f) {
            uint8_t b[65536];
            for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) d.insert(d.end(), b, b + n);
            fclose(f);
        }
        for (size_t i = 8; i + 4 <= d.size(); i += 4) { uint32_t v; memcpy(&v, &d[i], 4); taken.insert(v); }
    }
    check(taken.size() > 1000, "the game's BGM ids read (cached)");
    // the game tables, parsed with the same schemas
    std::vector<uint8_t> cb, sb, lb, mb_, tb, smb;
    music_rsz::File cat, ser, logo, scn;
    check(read(p, "natives/stm/product/sound/bgmuidatauserdata.user.2", cb) && cat.parse(cb, music_rsz::catalogue_schema(), false), "catalogue: parses");
    check(read(p, "natives/stm/product/message/sound/bgmseriesmessageuserdata.user.2", sb) && ser.parse(sb, music_rsz::series_schema(), false), "series table: parses");
    check(read(p, "natives/stm/product/gui/data/musicplayer_logo/bgmlogotexturecatalogdata_ver1230.user.2", lb) && logo.parse(lb, music_rsz::logo_schema(), false),
          "logo catalogue: parses");
    check(read(p, "natives/stm/product/flow/version_update/ver_02_0110/snd_cmn.scn.20", mb_) && scn.parse(mb_, music_rsz::scene_schema(), true), "scene: parses");
    std::map<std::string, std::string> titles, snames;
    check(read(p, "natives/stm/product/message/sound/bgmtitlemessage.msg.21", tb) && read_msg_texts(tb, 1, titles), "title messages: read");
    check(read(p, "natives/stm/product/message/sound/bgmseriesmessage.msg.21", smb) && read_msg_texts(smb, 1, snames), "series messages: read");
    std::map<uint32_t, std::vector<music_rsz::Value>> rows;
    for (size_t k = 1; k < cat.inst.size(); ++k) if (cat.types[k] == music_rsz::kCatRecord) rows[cat.inst[k][0].u] = cat.inst[k];
    std::map<std::string, std::map<std::string, std::string>> containers;   // container -> key -> prefab
    for (size_t k = 1; k < scn.inst.size(); ++k)
        if (scn.types[k] == music_rsz::kCmp)
            for (uint32_t d : scn.inst[k][5].refs) {
                const auto& dc = scn.inst[d];
                bool hash_ok = dc[1].u == music_rsz::key_hash(dc[0].s);
                if (!hash_ok) printf("    key %s: hash %08x, expected %08x\n", dc[0].s.c_str(), dc[1].u, music_rsz::key_hash(dc[0].s));
                containers[scn.inst[k][3].s][dc[0].s] = scn.inst[dc[2].u][1].s;
            }
    std::set<uint32_t> series_rows, logo_rows;
    for (size_t k = 1; k < ser.inst.size(); ++k) if (ser.types[k] == music_rsz::kSerRecord) series_rows.insert(ser.inst[k][0].u);
    for (size_t k = 1; k < logo.inst.size(); ++k) if (logo.types[k] == music_rsz::kLogoRow) logo_rows.insert(logo.inst[k][0].u);
    std::set<uint32_t> series_used;
    char b[256];
    for (auto& r : reg) {
        const bool gone = std::find(removed.begin(), removed.end(), r.id) != removed.end();
        char key[16];
        snprintf(key, sizeof key, "%09u", r.id);
        if (gone) {
            uint32_t to = r.alias;   // an alias: the track it plays (followed), else the main theme
            for (int depth = 0; depth < 16 && to && !rows.count(to); ++depth) {
                uint32_t next = 0;
                for (auto& x : reg) if (x.id == to) next = x.alias;
                to = next;
            }
            if (to && !rows.count(to)) to = 0;
            bool fb = true;
            for (int u = 1; u < 3; ++u) fb &= containers[music_slots::use_container(u)][key] == music_slots::paths_of(to ? to : 70012001, u).prefab_ref;
            if (to) snprintf(b, sizeof b, "%u \"%s\" (alias): no catalogue row, its number plays %u in the containers", r.id, r.title.c_str(), to);
            else snprintf(b, sizeof b, "%u \"%s\" (removed): no catalogue row, its number plays the main theme in the 3 containers", r.id, r.title.c_str());
            check(!rows.count(r.id) && fb, b);
            continue;
        }
        series_used.insert(r.series);
        const auto it = rows.find(r.id);
        snprintf(b, sizeof b, "%u \"%s\": catalogue row (series %u, sort last, StreamNG off), title message", r.id, r.title.c_str(), r.series);
        check(it != rows.end() && it->second[3].u == r.series && it->second[6].u > 1000000 && it->second[9].u == 0 &&
              titles["BgmTitleMessage" + std::to_string(r.id)] == r.title, b);
        for (int u = 0; u < 3; ++u) {
            const music_slots::UsePaths up = music_slots::paths_of(r.id, u);
            std::vector<uint8_t> pfb, cnt, el, pac, bank, stub, stream;
            const bool have = read(p, up.pfb, pfb) && read(p, up.cnt, cnt) && read(p, up.el, el) && read(p, up.pac, pac) && read(p, up.bank, bank) &&
                              read(p, up.stub, stub) && read(p, up.stream, stream);
            if (!have) {
                snprintf(b, sizeof b, "%u %s: absent (a mod without that bank)", r.id, music_slots::use_container(u));
                check(u == 0 && !containers[music_slots::use_container(u)].count(key) && it != rows.end() && it->second[11].u == 0, b);
                continue;
            }
            // bank: every object read exactly, sources in DIDX and the package, prefetch = head of the streamed media, one event in the event list
            std::vector<music_bank::Object> os;
            std::vector<music_bank::Chunk> cs;
            bool ok = music_bank::objects(bank, os) && music_bank::chunks(bank, cs);
            std::vector<music_bank::Stream> st;
            size_t head_end = 0;
            ok = ok && music_bank::spck_streams(stream, st, &head_end) && stub.size() == head_end && std::equal(stub.begin(), stub.end(), stream.begin());
            std::set<uint32_t> defined;
            for (auto& o : os) defined.insert(o.id);
            uint32_t ev = 0;
            int tracks = 0, segs = 0;
            const music_bank::Chunk* di = music_bank::chunk(cs, "DIDX");
            const music_bank::Chunk* da = music_bank::chunk(cs, "DATA");
            for (auto& o : os) {
                if (o.type == music_bank::kEvent) ev = o.id;
                if (o.type == music_bank::kMusicTrack) {
                    music_bank::Track t;
                    ok = ok && music_bank::read_track(bank, o, t) && t.consumed && defined.count(t.nb.parent);
                    for (auto& s : t.sources) {
                        bool in_pkg = false, pre_ok = false;
                        for (auto& x : st) in_pkg |= x.id == s.media;
                        for (size_t k = 0; di && k + 12 <= di->size; k += 12)
                            if (music_bank::rd32(bank, di->data + k) == s.media) {
                                const uint32_t off = music_bank::rd32(bank, di->data + k + 4), sz = music_bank::rd32(bank, di->data + k + 8);
                                for (auto& x : st)
                                    if (x.id == s.media && sz == s.in_memory)
                                        pre_ok = std::equal(bank.begin() + da->data + off, bank.begin() + da->data + off + sz, stream.begin() + x.offset);
                            }
                        ok = ok && in_pkg && pre_ok;
                    }
                    ++tracks;
                }
                if (o.type == music_bank::kMusicSegment) {
                    music_bank::Segment s;
                    ok = ok && music_bank::read_segment(bank, o, s) && s.consumed;
                    for (uint32_t c : s.children) ok = ok && defined.count(c);
                    ++segs;
                }
            }
            for (uint32_t id : music_bank::own_ids(bank)) ok = ok && !taken.count(id);
            bool trig = false;
            for (size_t i = 0; i + 8 <= el.size(); ++i) trig |= music_bank::rd32(el, i) == 0x84d27bf9 && music_bank::rd32(el, i + 4) == ev;
            const std::string stem = music_slots::stem_of(r.id, u);
            auto names = [&](const std::vector<uint8_t>& d) {
                std::string s;
                for (size_t i = 0; i + 1 < d.size(); i += 2) s += d[i + 1] == 0 && d[i] >= 32 && d[i] < 127 ? char(d[i]) : '\n';
                return s.find(stem) != std::string::npos;
            };
            snprintf(b, sizeof b, "%u %-18s: bank (%d tracks, %d segments) read exactly, ids new, package + prefetch, event list, prefab/container/package named",
                     r.id, music_slots::use_container(u), tracks, segs);
            check(ok && trig && tracks >= 2 && names(pfb) && names(cnt) && names(pac) && containers[music_slots::use_container(u)][key] == up.prefab_ref, b);
        }
    }
    {   // each series' rows: SortId in the order of the file names (numbers as numbers), whatever the titles
        std::map<uint32_t, std::vector<std::pair<std::string, uint32_t>>> by_series;   // series -> (file name, SortId)
        for (auto& r : reg)
            if (rows.count(r.id)) {
                const std::string k = r.key.rfind("mod:", 0) == 0 ? r.key.substr(4) : r.key.substr(r.key.find('/') + 1);
                by_series[r.series].push_back({ k, rows[r.id][6].u });
            }
        for (auto& [sid, v] : by_series) {
            std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return music_title::natural_less(a.first, b.first); });
            bool ok = true;
            for (size_t k = 0; k < v.size(); ++k) ok &= v[k].second == 1000000 + sid * 1000 + k + 1;
            snprintf(b, sizeof b, "series %u: %zu rows, SortId in file name order (1, 2, ... after the game's)", sid, v.size());
            check(ok, b);
        }
    }
    for (uint32_t sid : series_used) {
        char n3[8];
        snprintf(n3, sizeof n3, "%03u", sid);
        std::vector<uint8_t> tl, ts, pl, ps;
        const std::string d = "natives/stm/product/gui/data/musicplayer_logo/";
        const bool tex = read(p, d + "texture_l/tex_bgmsr" + n3 + "_iam.tex.241101895", tl) && read(p, d + "texture_s/tex_bgmsr" + n3 + "_s_iam.tex.241101895", ts) &&
                         read(p, d + "texture_l/prefab/tex_bgmsr" + n3 + "_iam.pfb.17", pl) && read(p, d + "texture_s/prefab/tex_bgmsr" + n3 + "_s_iam.pfb.17", ps);
        uint32_t fl = 0, fs = 0;
        if (tex) { memcpy(&fl, &tl[16], 4); memcpy(&fs, &ts[16], 4); }
        // the disc: corners transparent, centre opaque (BC3 alpha of the first block and of a centre block)
        auto alpha_block = [](const std::vector<uint8_t>& t, int S, int bx, int by) { return t[56 + (size_t(by) * (S / 4) + bx) * 16]; };
        snprintf(b, sizeof b, "series %u \"%s\": row, name, logo catalogue row, 512 + 256 BC3 discs (corner clear, centre opaque), prefabs",
                 sid, snames["BgmSeriesMessage" + std::to_string(sid)].c_str());
        check(tex && series_rows.count(sid) && logo_rows.count(sid) && !snames["BgmSeriesMessage" + std::to_string(sid)].empty() && fl == 78 && fs == 78 &&
              tl.size() == 56 + 512 * 512 && ts.size() == 56 + 256 * 256 && alpha_block(tl, 512, 0, 0) == 0 && alpha_block(tl, 512, 64, 64) == 255, b);
    }
}

int run(int argc, wchar_t** argv) {
    const std::wstring game = argv[2], work = argv[3], fake = work + L"\\game";
    printf("Added music: build, read back, cache, removal\n");
    cache_dirs::remove_tree(fake);
    CreateDirectoryW(work.c_str(), nullptr);
    CreateDirectoryW(fake.c_str(), nullptr);
    CreateDirectoryW((fake + L"\\reframework").c_str(), nullptr);
    const std::wstring mm = fake + L"\\reframework\\music_mods";
    copy_tree(exe_dir() + L"\\..\\stages\\tools\\testdata\\music", mm);
    for (int i = 4; i < argc; ++i) {
        std::wstring s = argv[i], name = s.substr(s.find_last_of(L"\\/") + 1);
        if (GetFileAttributesW(s.c_str()) & FILE_ATTRIBUTE_DIRECTORY) copy_tree(s, mm + L"\\" + name);
        else CopyFileW(s.c_str(), (mm + L"\\" + name).c_str(), FALSE);
    }
    PakReader base;
    if (!base.open(narrow(game + L"\\re_chunk_000.pak").c_str())) { printf("re_chunk_000.pak not readable\n"); return 1; }
    const std::wstring data = fake + L"\\reframework\\data\\SF6_MusicSlots_Data";
    slog_open(fake.c_str());
    const auto t0 = GetTickCount64();
    Run a = build_once(fake, base, work + L"\\music1.pak");
    printf("  first build: %zu tracks, %zu series, %zu converted, %zu skipped, %zu files, %llu ms\n", a.res.tracks, a.res.series, a.res.converted, a.res.skipped,
           a.res.files, GetTickCount64() - t0);
    check(a.built && a.res.tracks == 4 + size_t(argc - 4) && a.res.series == 2 && a.res.converted >= 4 && a.res.skipped == 0,
          "first build: the 4 tones converted, 2 series, every extra source (an audio file or a music mod at the top) added");
    check(GetFileAttributesW((mm + L"\\README.txt").c_str()) != INVALID_FILE_ATTRIBUTES, "music_mods\\README.txt written");
    verify(a.pak, data, base, {});
    Run c = build_once(fake, base, work + L"\\music2.pak");
    PakReader p1, p2;
    bool same = p1.open(narrow(a.pak).c_str()) && p2.open(narrow(c.pak).c_str()) && p1.entry_count() == p2.entry_count();
    if (same) {
        std::vector<Reg> reg = registry(data);
        for (auto& r : reg)
            for (int u = 0; u < 3; ++u) {
                const music_slots::UsePaths up = music_slots::paths_of(r.id, u);
                for (auto& path : { up.bank, up.stream, up.el }) {
                    std::vector<uint8_t> x, y;
                    const bool hx = read(p1, path, x), hy = read(p2, path, y);
                    same &= hx == hy && x == y;
                }
            }
    }
    check(c.built && c.res.converted == 0 && c.res.cached == a.res.cached + a.res.converted && same, "second build: all from the cache, the same numbers and files");
    // a file removed: its number stays, playing the game's main theme
    std::vector<Reg> reg = registry(data);
    uint32_t gone = 0;
    for (auto& r : reg) if (r.title == "Tone A (mp3)") gone = r.id;
    DeleteFileW((mm + L"\\Tone A (mp3).mp3").c_str());
    Run d = build_once(fake, base, work + L"\\music3.pak");
    check(d.built && d.res.removed == 1 && gone, "third build: the removed file's number kept");
    verify(d.pak, data, base, { gone });
    return g_fails ? 1 : 0;
}

// stagetest --music-dir <game dir> <scratch game dir>: one build of <scratch>\reframework\music_mods with the registry and cache
// found there, every structure checked, then the list: series, place (SortId), number, title, file
int run_dir(int argc, wchar_t** argv) {
    (void)argc;
    const std::wstring game = argv[2], fake = argv[3];
    PakReader base;
    if (!base.open(narrow(game + L"\\re_chunk_000.pak").c_str())) { printf("re_chunk_000.pak not readable\n"); return 1; }
    slog_open(fake.c_str());
    const std::wstring data = fake + L"\\reframework\\data\\SF6_MusicSlots_Data";
    Run a = build_once(fake, base, fake + L"\\music_check.pak");
    printf("  build: %zu tracks, %zu series, %zu converted, %zu from the cache, %zu removed, %zu skipped\n", a.res.tracks, a.res.series,
           a.res.converted, a.res.cached, a.res.removed, a.res.skipped);
    check(a.built, "built");
    std::vector<uint32_t> removed;
    PakReader p;
    std::vector<uint8_t> cb;
    music_rsz::File cat;
    std::map<uint32_t, uint32_t> sort;
    if (p.open(narrow(a.pak).c_str()) && read(p, "natives/stm/product/sound/bgmuidatauserdata.user.2", cb) && cat.parse(cb, music_rsz::catalogue_schema(), false))
        for (size_t k = 1; k < cat.inst.size(); ++k) if (cat.types[k] == music_rsz::kCatRecord) sort[cat.inst[k][0].u] = cat.inst[k][6].u;
    std::vector<Reg> reg = registry(data);
    for (auto& r : reg) if (!sort.count(r.id)) removed.push_back(r.id);
    verify(a.pak, data, base, removed);
    // a removed track has no place (sort[] would add one: it then listed at place 0, not "removed")
    auto place = [&](uint32_t id) { auto it = sort.find(id); return it == sort.end() ? UINT32_MAX : it->second; };
    std::sort(reg.begin(), reg.end(), [&](const Reg& x, const Reg& y) { return place(x.id) != place(y.id) ? place(x.id) < place(y.id) : x.id < y.id; });
    printf("LIST series | place | id | title | key\n");
    for (auto& r : reg)
        printf("LIST %u | %s | %u | %s | %s\n", r.series, sort.count(r.id) ? std::to_string(sort[r.id] % 1000).c_str() : "removed", r.id, r.title.c_str(), r.key.c_str());
    return g_fails ? 1 : 0;
}

// stagetest --music-list <game dir>: the game's own Music Player catalogue (re_chunk_000.pak), one line per row in SortId order:
// id, series number and name, SortId, English title. Tab separated.
int list_game(int argc, wchar_t** argv) {
    (void)argc;
    PakReader base;
    if (!base.open(narrow(std::wstring(argv[2]) + L"\\re_chunk_000.pak").c_str())) { printf("re_chunk_000.pak not readable\n"); return 1; }
    std::vector<uint8_t> cb, tb, smb;
    music_rsz::File cat;
    std::map<std::string, std::string> titles, snames;
    if (!read(base, "natives/stm/product/sound/bgmuidatauserdata.user.2", cb) || !cat.parse(cb, music_rsz::catalogue_schema(), false)) { printf("catalogue not read\n"); return 1; }
    if (!read(base, "natives/stm/product/message/sound/bgmtitlemessage.msg.21", tb) || !read_msg_texts(tb, 1, titles)) { printf("titles not read\n"); return 1; }
    if (!read(base, "natives/stm/product/message/sound/bgmseriesmessage.msg.21", smb) || !read_msg_texts(smb, 1, snames)) { printf("series names not read\n"); return 1; }
    struct Row { uint32_t id, series, sort; };
    std::vector<Row> rows;
    for (size_t k = 1; k < cat.inst.size(); ++k)
        if (cat.types[k] == music_rsz::kCatRecord) rows.push_back({ cat.inst[k][0].u, cat.inst[k][3].u, cat.inst[k][6].u });
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.sort != b.sort ? a.sort < b.sort : a.id < b.id; });
    for (const Row& r : rows)
        printf("%u\t%u\t%s\t%u\t%s\n", r.id, r.series, snames["BgmSeriesMessage" + std::to_string(r.series)].c_str(), r.sort,
               titles["BgmTitleMessage" + std::to_string(r.id)].c_str());
    printf("%zu rows\n", rows.size());
    return 0;
}

// stagetest --music-base <game dir> <out.pak>: a stand-in for re_chunk_000.pak in a scratch game folder (the game's is 90 GB),
// holding only the game files the added music reads, copied from the game's pak (read only): its tables and logo templates, the
// template and fallback tracks' files, and every game track's banks and packages (the ids an added track must avoid). The whole
// stage loader (stagetest <scratch game dir>) then builds the music, the stage mods' music options included, on that folder.
int music_base(int argc, wchar_t** argv) {
    (void)argc;
    PakReader base;
    if (!base.open(narrow(std::wstring(argv[2]) + L"\\re_chunk_000.pak").c_str())) { printf("re_chunk_000.pak not readable\n"); return 1; }
    const std::string logo = "natives/stm/product/gui/data/musicplayer_logo/";
    std::vector<std::string> paths = { "natives/stm/product/sound/bgmuidatauserdata.user.2", "natives/stm/product/message/sound/bgmtitlemessage.msg.21",
                                       "natives/stm/product/message/sound/bgmseriesmessageuserdata.user.2", "natives/stm/product/message/sound/bgmseriesmessage.msg.21",
                                       logo + "bgmlogotexturecatalogdata_ver1230.user.2", "natives/stm/product/flow/version_update/ver_02_0110/snd_cmn.scn.20",
                                       logo + "texture_l/tex_bgmsr001_iam.tex.241101895", logo + "texture_s/tex_bgmsr001_s_iam.tex.241101895",
                                       logo + "texture_l/prefab/tex_bgmsr001_iam.pfb.17", logo + "texture_s/prefab/tex_bgmsr001_s_iam.pfb.17" };
    std::vector<uint8_t> cb;
    music_rsz::File cat;
    if (!read(base, paths[0], cb) || !cat.parse(cb, music_rsz::catalogue_schema(), false)) { printf("catalogue not read\n"); return 1; }
    std::set<uint32_t> tracks = { 70009018, 70012001 };   // the template, the fallback
    for (size_t k = 1; k < cat.inst.size(); ++k)
        if (cat.types[k] == music_rsz::kCatRecord && cat.inst[k][1].u == 1 && cat.inst[k][0].u / 10000000 == 7) tracks.insert(cat.inst[k][0].u);
    for (uint32_t t : tracks)
        for (int u = 0; u < 3; ++u) {
            const music_slots::UsePaths p = music_slots::paths_of(t, u);
            for (auto& q : { p.pfb, p.cnt, p.el, p.pac, p.bank, p.stub }) paths.push_back(q);
        }
    PakWriter w;
    size_t n = 0, bytes = 0;
    for (auto& p : paths) {
        std::vector<uint8_t> d;
        if (!read(base, p, d)) continue;
        bytes += d.size();
        w.add_uncompressed(pak_path_hash(std::string_view(p)), std::move(d));
        ++n;
    }
    const bool ok = w.write(narrow(argv[3]).c_str());
    printf("%s: %zu of %zu game files (%zu tracks), %.1f MB%s\n", narrow(argv[3]).c_str(), n, paths.size(), tracks.size(), bytes / 1048576.0, ok ? "" : " NOT WRITTEN");
    return ok ? 0 : 1;
}

// stagetest --music-check <game dir> <scratch game dir> <its stage pak>: the music the whole stage loader built there, every
// structure checked (verify, as --music), then each stage mod's song: its media carried byte for byte (the registry's digest of
// it), Wwise Vorbis in each of its three banks, their prefetch the media's head ending on a packet boundary. Then the list.
int music_check(int argc, wchar_t** argv) {
    (void)argc;
    const std::wstring game = argv[2], fake = argv[3], pak = argv[4];
    PakReader base;
    if (!base.open(narrow(game + L"\\re_chunk_000.pak").c_str())) { printf("re_chunk_000.pak not readable\n"); return 1; }
    const std::wstring data = fake + L"\\reframework\\data\\SF6_MusicSlots_Data";
    PakReader p;
    std::vector<uint8_t> cb;
    music_rsz::File cat;
    std::map<uint32_t, uint32_t> sort;
    check(p.open(narrow(pak).c_str()) && read(p, "natives/stm/product/sound/bgmuidatauserdata.user.2", cb) && cat.parse(cb, music_rsz::catalogue_schema(), false),
          "the stage pak holds the music's catalogue");
    for (size_t k = 1; k < cat.inst.size(); ++k) if (cat.types[k] == music_rsz::kCatRecord) sort[cat.inst[k][0].u] = cat.inst[k][6].u;
    std::vector<Reg> reg = registry(data);
    std::vector<uint32_t> removed;
    for (auto& r : reg) if (!sort.count(r.id)) removed.push_back(r.id);
    verify(pak, data, base, removed);
    char b[300];
    size_t songs = 0;
    for (auto& r : reg) {
        if (r.key.rfind("stage:", 0) != 0 || !sort.count(r.id)) continue;
        ++songs;
        bool ok = true;
        uint32_t shared_hash = 0;
        for (int u = 0; u < 3; ++u) {
            const music_slots::UsePaths up = music_slots::paths_of(r.id, u);
            std::vector<uint8_t> bank, stream;
            std::vector<music_bank::Stream> st;
            ok = ok && read(p, up.bank, bank) && read(p, up.stream, stream) && music_bank::spck_streams(stream, st) && st.size() == 1;
            if (!ok) break;
            const std::vector<uint8_t> media(stream.begin() + st[0].offset, stream.begin() + st[0].offset + st[0].size);
            music_bank::Vorbis v;
            ok = ok && music_bank::vorbis_layout(media, v);
            uint64_t h = 1469598103934665603ull;
            for (uint8_t c : media) { h ^= c; h *= 1099511628211ull; }
            char dg[64];
            snprintf(dg, sizeof dg, "wem%016llx_%zu", (unsigned long long)h, media.size());
            ok = ok && r.audio == dg;
            if (u == 0) shared_hash = uint32_t(h); else ok = ok && shared_hash == uint32_t(h);
            // every source of its tracks: Vorbis, prefetched, the prefetch the media's head up to a packet boundary
            std::vector<music_bank::Object> os;
            std::vector<music_bank::Chunk> cs;
            ok = ok && music_bank::objects(bank, os) && music_bank::chunks(bank, cs);
            const music_bank::Chunk* di = music_bank::chunk(cs, "DIDX");
            ok = ok && di && di->size == 12 && music_bank::rd32(bank, di->data) == st[0].id;
            const uint32_t pre = ok ? music_bank::rd32(bank, di->data + 8) : 0;
            for (auto& o : os) {
                if (o.type != music_bank::kMusicTrack || !ok) continue;
                music_bank::Track t;
                ok = music_bank::read_track(bank, o, t);
                for (auto& s : t.sources) ok = ok && s.plugin == music_bank::kPluginVorbis && s.media == st[0].id && s.in_memory == pre;
            }
            size_t q = v.audio;
            while (q < pre && q + 2 <= v.data_end) { uint16_t n; memcpy(&n, &media[q], 2); q += 2 + n; }
            ok = ok && q == pre && pre > v.audio;
        }
        snprintf(b, sizeof b, "%u \"%s\": its stage mod's song carried byte for byte, Wwise Vorbis in its 3 banks, prefetch on a packet boundary",
                 r.id, r.title.c_str());
        check(ok, b);
    }
    printf("  %zu stage mod song(s) checked\n", songs);
    // a removed track has no place (sort[] would add one: it then listed at place 0, not "removed")
    auto place = [&](uint32_t id) { auto it = sort.find(id); return it == sort.end() ? UINT32_MAX : it->second; };
    std::sort(reg.begin(), reg.end(), [&](const Reg& x, const Reg& y) { return place(x.id) != place(y.id) ? place(x.id) < place(y.id) : x.id < y.id; });
    printf("LIST series | place | id | title | key\n");
    for (auto& r : reg)
        printf("LIST %u | %s | %u | %s | %s\n", r.series, sort.count(r.id) ? std::to_string(sort[r.id] % 1000).c_str() : "removed", r.id, r.title.c_str(), r.key.c_str());
    return g_fails ? 1 : 0;
}

}  // namespace mt

int wmain(int argc, wchar_t** argv) {
    if (argc >= 2 && wcscmp(argv[1], L"--selftest") == 0) {
        test_classify();
        test_overrides();
        test_addons();
        test_pictures();
        test_titles();
        test_ui();
        test_huds();
        test_pic_cache();
        test_title_fill();
        test_title_sounds();
        test_title_audio();
        test_sound_mods();
        test_vfx_mods();
        test_title_movie();
        test_cache_dirs();
        test_music_titles();
        test_music_numbers();
        test_music_level();
        test_stage_music();
        printf(g_fails ? "%d FAILED\n" : "all ok\n", g_fails);
        return g_fails ? 1 : 0;
    }
    if (argc >= 3 && wcscmp(argv[1], L"--make-base") == 0) return make_base(argc, argv);
    if (argc >= 3 && wcscmp(argv[1], L"--check-title-banks") == 0) return check_title_banks(argc, argv);
    if (argc >= 3 && wcscmp(argv[1], L"--loudness") == 0) {        // the loader's own measure of audio files (as it converts them)
        for (int i = 2; i < argc; ++i) {
            std::vector<uint8_t> raw;
            FILE* f = _wfopen(argv[i], L"rb");
            if (f) { fseek(f, 0, SEEK_END); raw.resize(size_t(ftell(f))); fseek(f, 0, SEEK_SET); raw.resize(fread(raw.data(), 1, raw.size(), f)); fclose(f); }
            music_wem::Pcm p;
            std::string err;
            if (raw.empty() || !music_wem::decode(raw.data(), raw.size(), p, &err)) { wprintf(L"%ls: not read\n", argv[i]); continue; }
            music_wem::to_stereo(p);
            music_wem::resample(p, 48000);
            const double pk = music_wem::peak_db(p);
            const double secs = double(p.frames()) / p.rate;
            const music_wem::Norm n = music_wem::normalize(p, music_wem::kThemesLevel);   // what the loader would apply
            if (!n.measured) { wprintf(L"  not measured (silent)  %ls\n", argv[i]); continue; }
            wprintf(L"%7.2f LUFS  typical %7.2f  peak %6.2f dBFS  %6.1f s  gain %+6.2f dB%ls  %ls\n", n.lufs, n.typical, pk, secs, n.gain_db,
                    n.capped ? L" (capped)" : L"", argv[i]);
        }
        return 0;
    }
    if (argc >= 4 && wcscmp(argv[1], L"--music") == 0) return mt::run(argc, argv);
    if (argc >= 4 && wcscmp(argv[1], L"--music-dir") == 0) return mt::run_dir(argc, argv);
    if (argc >= 3 && wcscmp(argv[1], L"--music-list") == 0) return mt::list_game(argc, argv);
    if (argc >= 4 && wcscmp(argv[1], L"--music-base") == 0) return mt::music_base(argc, argv);
    if (argc >= 5 && wcscmp(argv[1], L"--music-check") == 0) return mt::music_check(argc, argv);
    if (argc >= 5 && wcscmp(argv[1], L"--convert-title-banks") == 0) return convert_title_banks(argc, argv);
    if (argc >= 5 && wcscmp(argv[1], L"--words") == 0) {      // --words <in.efx> <out.efx> <added ref, lower case>...: vfx_words::both_ways
        std::ifstream in(argv[2], std::ios::binary);
        std::vector<uint8_t> d((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        std::set<std::string> adds;
        for (int i = 4; i < argc; ++i) { std::string a; for (const wchar_t* c = argv[i]; *c; ++c) a += char(*c); adds.insert(a); }
        const size_t n = vfx_words::both_ways(d, [&](const std::string& ref) { return adds.count(ref) != 0; });
        std::ofstream(argv[3], std::ios::binary).write(reinterpret_cast<const char*>(d.data()), std::streamsize(d.size()));
        printf("%zu\n", n);
        return 0;
    }
    if (argc < 2) { fprintf(stderr, "usage: stagetest <fake game dir> | stagetest --selftest | stagetest --make-base <out.pak> <path>...\n"); return 2; }
    slog_open(argv[1]);
    std::vector<StageVariant> vars;
    stage_loader_run(argv[1], vars);
    for (auto& v : vars)
        printf("%s  stage %u (%s)  \"%s\"  %zu files%s%s  %s: %s\n", v.key.c_str(), v.stage_id, v.ess.c_str(), v.name.c_str(),
               v.redirects.size(), v.has_preview ? "  preview" : "", v.banner.empty() ? "" : (" (" + v.banner + ")").c_str(),
               !v.look_of.empty() ? ("LOOK of " + v.look_of + (v.tile ? " (tile)" : " (variation)")).c_str() : v.tile ? "TILE" : "variation",
               v.kind_reason.c_str());
    print_titles();
    print_ui();
    {   // what SF6VfxSlots_List gives (the proxy's export is this call)
        const int need = stage_loader_vfx_list(nullptr, 0);
        std::string text(size_t(need > 0 ? need : 0) + 1, '\0');
        const int got = stage_loader_vfx_list(text.data(), int(text.size()));
        printf("VFX LIST (%d bytes):\n%s", got, got > 0 ? text.c_str() : "");
    }
    return 0;
}
