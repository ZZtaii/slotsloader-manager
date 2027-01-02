#pragma once
// VFX mods (reframework\vfx_mods\<Character>\, placed by the Manager 18/12): a mod's VFX files under natives/stm/product/vfx/ (any case):
// a fighter's effects (character/fgm/esfNNN/...), common effects (character/cmn/...), and the resources effects name (resource/texture
// *.tex, resource/material *.mdf2, resource/mesh *.mesh, *.uvs, curves *.ucurve ...). They are NEVER served at the game's paths: each
// (mod, fighter) is a "VFX slot", a private copy of everything the mod changes that the game reaches from that fighter's effect
// containers and from the common ones, which the Color Mod gives to one fight side. A mod whose files name no fighter makes one
// "common slot" (fighter 0): the common chain alone.
//
// References (whole-pak scan 18/12, C:\t\vfxscan\vfxrefs.tsv: every efx, MDF, UVS, PFB, SCN, USR, CLIP of re_chunk_000.pak and the dlc
// paks): a file names another by a UTF-16 string "Product/VFX/<folders>/<name>.<ext>", no natives/stm, no version number (131 068 in
// efx, 9 740 in materials, 511 in UV sequences, 11 393 in prefabs, 12 763 in scenes, 1 929 in .user); no ASCII form, no other form.
// A private copy names a private file by the same string with its ROOT replaced, same length, nothing else in the file moving:
//     Product/VFX/Character/FGM/         -> _vfxslots/<key>/c/          (key: "x" + 12 lower-case hex digits, 13 characters)
//     Product/VFX/Character/CMN/         -> _vfxslots/<key>/m/
//     Product/VFX/Resource/Texture/      -> _vfxslots/<key>/rtex/
//     Product/VFX/Resource/Material/     -> _vfxslots/<key>/rmatl/
//     Product/VFX/Resource/Mesh/         -> _vfxslots/<key>/h/
//     any other (a resource outside Product/VFX/ too): its whole folder ("Product/VFX/Character/RZV/Curve/", 32) -> _vfxslots/<key>/<code>/ (code: base-36 digits of a hash
//     of the folder, as many as the length needs (7 there); a folder shorter than 26 characters cannot take one: such a file stays the
//     game's, said in the log; the game names only shaders there, Product/VFX/*.vsdf).
// Served in the stage pak at natives/stm/<the private string, lower case>.<version> (the mod's file's version, else the game's).
//
// The chain (fixed point): the files the game reaches from the roots through their references, read from the mod where it has the file
// (changed or new), else from the game. Roots: the fighter's containers, named by its costume scenes (charparam/esf/esfNNN/
// esfNNN{v,a}NN.scn.20), and the common containers, named by the game's common fighter scene (read by its pak hash, its name is unknown;
// probe run4_sa2 18/12: the battle load adds them to each fight side's effect managers, fighter, projectiles and after-images, as it adds
// the fighter's); a root is a .user holding an app.vfx.VfxDataContainer. A common slot's roots: every fighter's containers and the
// common ones (a fighter's prefabs name common effects: the Drive effects, cmn/effecteditor/efd_10_drive_*, are named by ~30
// fighters' prefabs, never by the common containers), so its pairs hold fighters' containers too. A file is PRIVATE when it is the mod's or names a private file,
// to the end. Game files are read only where they can name something: containers, prefabs, efx; materials and UV sequences only when
// the mod has a texture or another file they name. A file of the mod that no reached file names is left out (logged): never served. A
// file of the mod under a version the game does not read (".mdf2.21") is left out too, but an older texture (".tex.143230113") is
// converted (convert_old_texture). The mod's gaps stay gaps: a reference to a
// file neither the mod nor the game has keeps its path.
//
// SF6VfxSlots_List (amd_ags_x64.dll): one line per slot the stage pak holds the copies of, "key\tfighter\tname\tcontainers\tshapes\n":
//   fighter    the number (28 for esf028); 0 = a common slot, its containers any fighter's and the common ones (a Color Mod before 18/12
//              drops such a line)
//   name       as the player knows it (its modinfo.ini's name, else its archive's or folder's; a tab or line break becomes a space)
//   containers the slot's private containers, ";"-separated, each "<private>=<the game's it replaces>", resource paths as the game names
//              them (no natives/stm, no version number); the fighter's and the common ones:
//       _vfxslots/<key>/c/esf028/EffectProvider/epv_esf028_skill_2850.user=Product/VFX/Character/FGM/esf028/EffectProvider/epv_esf028_skill_2850.user
//       _vfxslots/<key>/m/EffectProvider/epv_cmn_000_00.user=Product/VFX/Character/CMN/EffectProvider/epv_cmn_000_00.user
//   shapes     per container, in the same order, ";"-separated, "<the copy's>=<the game's>": what each file holds (rsz_shape,
//              "<type hash>:<count>,..."): the Color Mod puts a copy in once the game has filled it with that much (its readiness,
//              vfx_swap.hpp). A Color Mod before 18/12 reads 4 columns and ignores this one.
//   words      (22/12, only when there are any) the slot's effects whose words have a flipped copy for a fighter who faces left
//              (vfx_words.hpp), ";"-separated private paths, lower case; an older Color Mod ignores the column
//
// SF6VfxSlots_Merged (22/12): a fighter's slot and a common slot chosen together. The Drive effects are named by each fighter's own
// prefabs, so a fighter with a VFX mod or colour of his own had his slot's containers, which name the game's common effects: a common
// mod's Drive Impact never showed. For each pair, the few prefabs and containers of the fighter's slot that name a file of the common
// slot, once more, naming both slots' copies. One line per pair that needs one: "key\tfighter slot's key\tcommon slot's key\t
// containers\tshapes\n". A common effect that both change stays the fighter's slot's.
//
// The same list holds (2/1/2027) a fighter's mod and his VFX colour chosen together: "key\tthe mod's slot\tthe colour slot\t...". A
// container names one copy of each effect, and the two slots each have their own: with a colour on, a mod that adds an aura was not
// seen. combine_slots: the files both slots hold a copy of, once more, naming the mod's copy where the mod has the file, else the
// colour's. What only one of the two holds stays that slot's. A combined slot is merged with each common slot like any fighter's.
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace vfx_mods {

// A natives path (any case, '/' or '\\') under natives/stm/product/vfx/
bool is_vfx_path(const std::string& natives_path);
// A resource an effect may name outside that folder (20/12, JP VFX Color Pack: 12 effects name a reflection map the pack adds under
// product/light/localcubemap/; left out, those effects named a file nobody had and the game drew nothing): natives/stm/product/...,
// a texture, material, mesh, UV sequence or curve
bool is_resource_path(const std::string& natives_path);
// The fighter folder of a VFX path: natives/stm/product/vfx/character/fgm/esfNNN/... -> NNN; 0 any other VFX path; -1 not a VFX path
int fighter_folder(const std::string& natives_path);
// "esf028"
std::string esf_name(int fighter);
// A mod's VFX of one fighter (0: its common slot): "x" and 12 hex digits of its place in vfx_mods (lower case) and the fighter, the
// same at each launch
std::string vfx_key(const std::string& rel, int fighter);

// "natives/stm/Product/VFX/a/b.efx.3474371" -> "product/vfx/a/b.efx" (lower case: a reference as compared) and its version
// ("3474371"); "" when not under natives/stm/ or without a number after its last dot
std::string ref_of(const std::string& natives_path, std::string* version = nullptr);
// The version the game reads a file of this extension at (".efx" 3474371, ".pfb" 17, ".user" 2, ".tex" 241101895, ".mdf2" 31,
// ".uvs" 7, ".mesh" 230110883, ".ucurve" 53, ".scn" 20); "" for another extension
std::string game_version(const std::string& ref);
// A texture made for the game before it moved its textures to 241101895 (".tex.143230113", most mods of before 2026's update; every
// texture of "Text Effects" 3129, whose words drew nothing): the two layouts are the same, only the version differs, in the name and at
// byte 4. Gives the file as the game reads it; false when it is not such a texture.
bool convert_old_texture(const std::string& ref, std::string& version, const std::vector<uint8_t>& data, std::vector<uint8_t>& out);
// "natives/stm/" + ref (lower case) + "." + version
std::string natives_of(const std::string& ref, const std::string& version);

// The private form of a reference (as written, any case) in slot `key`: the same length, its root replaced (see the header). False
// when its folder is too short to take one.
bool private_ref(const std::string& ref, const std::string& key, std::string& out);

// The references a file names: every UTF-16LE string starting "Product/VFX/" (any case) up to its first character that is not
// printable ASCII (space included), as written, and where it starts; under another folder of Product/, resources only (is_resource_path)
struct Ref { size_t at = 0; std::string text; };
std::vector<Ref> refs_in(const std::vector<uint8_t>& data);
// Every reference in `data` whose lower-case form is in `priv` rewritten to its private form in slot `key` (same length). Returns the
// number rewritten.
size_t rewrite_refs(std::vector<uint8_t>& data, const std::set<std::string>& priv, const std::string& key);

// murmur3_32 of a type's name (seed 0xFFFFFFFF): the RSZ's type hash ("app.vfx.VfxDataContainer", "via.Prefab")
uint32_t type_hash(const std::string& type_name);
// What a .user file (USR + RSZ) holds: its RSZ instances counted by type hash, "<8 lower-case hex digits>:<count>,..." in hash order;
// "" when it is not one
std::string rsz_shape(const std::vector<uint8_t>& user);

// The data of a file of the game by its natives path (lower case); false when the game has none
using ReadFn = std::function<bool(const std::string& natives_path, std::vector<uint8_t>& out)>;
// The data of a file of the game by its pak hash (the common fighter scene: its name is unknown); false when absent
using ReadHashFn = std::function<bool(uint64_t hash, std::vector<uint8_t>& out)>;
constexpr uint64_t kCommonSceneHash = 0xAF520A9DD59892F3ull;   // SCN: esf000's action + motion bank, the CMN containers (scan 18/12)

// The kinds of file a slot counts
enum Kind : int {
    kFighterEfx, kFighterPrefab, kFighterContainer,          // under character/fgm/esfNNN/
    kOtherEfx, kOtherPrefab, kOtherContainer,                // any other folder (character/cmn/, a new character/rzv/ ...)
    kTexture, kMaterial, kMesh, kUvs, kCurve, kOther, kKinds
};
const char* kind_name(int k);
Kind kind_of(const std::string& ref);

// A mod's VFX files, each compared with the game's once (for all its slots)
enum State : int { kChanged, kAdded, kIdentical, kOtherVersion };
struct ModFile {
    std::string ref;                                   // lower case, as compared
    std::string version;                               // its file's
    const std::vector<uint8_t>* data = nullptr;
    std::shared_ptr<std::vector<uint8_t>> own;         // data's bytes when converted (convert_old_texture), else null
    State state = kChanged;
    Kind kind = kOther;
    int folder = 0;                                    // fighter_folder (-1: a resource outside the VFX folder)
};
struct ModIndex {
    std::vector<ModFile> files;
    std::unordered_map<std::string, size_t> used;      // ref -> files[i], changed or added
    std::set<std::string> backwards;                   // its UV sequences whose picture is drawn backwards (find_backwards)
    bool common_stays = false;                         // a file of the common effects is never copied for naming a private one: the colour
                                                       // slots' grey pictures are the Drive's and the hit sparks' too, which Drive Colors paints
};
// mod: natives path (lower case, with its version) -> bytes; its VFX files and resources only are kept
ModIndex index_mod(const std::map<std::string, std::vector<uint8_t>>& mod, const ReadFn& game);
// The mod's own UV sequences whose picture of words is drawn backwards (vfx_words.hpp), into mod.backwards. decode: a texture of the
// game's version -> RGBA. The scores for the log.
using DecodeFn = std::function<bool(const std::vector<uint8_t>& tex, std::vector<uint8_t>& rgba, int& w, int& h)>;
std::string find_backwards(ModIndex& mod, const DecodeFn& decode);
// The slots of a mod: each fighter whose folder holds a changed or new file of the mod and who has a costume scene (the game plays
// it), else, when the mod changes or adds anything in the VFX folder, one common slot {0}
std::vector<int> slot_fighters(const ModIndex& mod, const ReadFn& game);

// What the slots of one pass share: the game's files read (their references) and each fighter's roots
struct GameCache {
    struct File { bool exists = false, container = false; std::vector<std::string> refs; };   // refs: lower case, once each
    std::unordered_map<std::string, File> files;       // by reference
    std::map<int, std::vector<std::pair<std::string, std::string>>> roots;  // fighter (0: common) -> (ref, as written)
    std::map<int, size_t> scenes;                      // fighter -> its costume scenes read
    std::vector<int> fighters;                         // every fighter with a v00 costume scene (1..999), for the common slots
    bool fighters_known = false;
    size_t reads = 0;
};

struct KindCount {
    size_t changed = 0, added = 0, identical = 0, other_version = 0;   // the mod's files of the slot's own (its fighter's folder, others)
    size_t served = 0;                                 // of changed + added: private
    size_t game = 0;                                   // the game's files made private because they name a private file
};
struct Chain {
    bool ok = false;
    std::string why;                                                    // !ok: why the slot has nothing to serve
    std::vector<std::pair<std::string, std::vector<uint8_t>>> files;    // natives path (lower case) -> bytes, the slot's copies
    std::vector<std::string> containers;                                // "<private>=<the game's>" per private container (see above)
    std::vector<std::string> shapes;                                    // "<rsz_shape of the copy>=<of the game's>", same order
    std::vector<std::string> skipped;                                   // the mod's files not used (the log), with why
    std::vector<std::string> words;                                     // private references (lower case) of the efx given flipped words
    size_t words_made = 0;                                              // the words in them
    std::map<std::string, std::string> priv;                            // every private file: the game's reference -> the private one (lower case)
    std::vector<std::pair<std::string, std::vector<uint8_t>>> namers;   // its prefabs and containers: the game's reference -> the copy's bytes
    std::set<std::string> served;                                       // the mod's files served (references)
    std::map<std::string, size_t> copy_of;                              // every private file: its place in files
    KindCount kinds[kKinds];
    size_t scenes = 0;                                                  // the fighter's costume scenes read (common slot: 0)
    size_t roots = 0, roots_common = 0;                                 // containers named (fighter's / common)
    size_t reached = 0;                                                 // files the chain holds (game's and mod's)
    size_t containers_mod = 0;                                          // private containers whose file is the mod's
    size_t no_private_form = 0;                                         // would be private, their folder cannot take a private root
    size_t left = 0;                                                    // references in a copy still at a private file's game path
    uint64_t bytes = 0;
};
// The slot `key` of fighter `fighter` (0: common): its roots, the chain, the private copies. cache: shared by the slots of one pass
// (nullptr: a fresh one).
Chain build_chain(const std::string& key, int fighter, const ModIndex& mod, const ReadFn& game, const ReadHashFn& game_hash,
                  GameCache* cache = nullptr);

// A slot as the plugin is told
struct Slot {
    std::string key;
    int fighter = -1;                                                   // 0: a common slot
    std::string name;                                                   // as the player knows it
    std::string rel;                                                    // its place in vfx_mods (the log)
    std::vector<std::string> containers;                                // Chain::containers
    std::vector<std::string> shapes;                                    // Chain::shapes
    std::vector<std::string> words;                                     // Chain::words
    std::string with_fighter, with_common;                              // a merged slot (SF6VfxSlots_Merged): the two slots' keys
};
// What a merge needs of a slot
struct MergePart {
    std::string key;
    int fighter = 0;
    std::map<std::string, std::string> priv;                            // Chain::priv
    std::vector<std::pair<std::string, std::vector<uint8_t>>> namers;   // Chain::namers (a fighter's slot)
    std::vector<std::string> containers, shapes;                        // Chain's (a fighter's slot)
    std::set<std::string> served;                                       // Chain::served (a fighter's slot)
    std::map<std::string, std::vector<uint8_t>> leaves;                 // a colour slot's efx, materials and UV sequences: reference -> the copy's bytes
};
// The fighter's slot `f` with the common slot `c`: the copies to add (natives path -> bytes) and the merged slot; false when none of its
// prefabs or containers names a file of the common slot
bool merge_slots(const MergePart& f, const MergePart& c, std::vector<std::pair<std::string, std::vector<uint8_t>>>& files, Slot& out);
// The fighter's mod slot `m` with his colour slot `c` (see SF6VfxSlots_Merged above): the copies to add, the combined slot and what a merge
// with a common slot needs of it; false when no file is in both (each slot's containers then do as they are). common: the files the
// common slots hold: a prefab under a combined file that names one of them is copied too, or its merge could not reach it.
bool combine_slots(const MergePart& m, const MergePart& c, const std::set<std::string>& common, std::vector<std::pair<std::string, std::vector<uint8_t>>>& files, Slot& out,
                   MergePart& part);
// One line per slot, "key\tfighter\tname\tcontainers\tshapes[\twords]\n" (SF6VfxSlots_List); the merged slots are not in it
std::string slots_text(const std::vector<Slot>& slots);
// The merged slots, "key\tfighter slot\tcommon slot\tcontainers\tshapes\n" (SF6VfxSlots_Merged)
std::string merged_text(const std::vector<Slot>& slots);
// The private container path of a "<private>=<game's>" entry, as a natives path in the pak: natives/stm/<private>.2
std::string container_pak_path(const std::string& entry);

}  // namespace vfx_mods
