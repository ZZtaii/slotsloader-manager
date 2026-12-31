# Slotsloader Manager contract

ZZtaii's Slotsloader Manager installs costume mods for the Slots Loader and reads what
the loader wrote at the last launch. This page says what our loader (`amd_ags_x64.dll`,
`costumes/loader/loader_core.cpp`) provides to the Manager, under which **contract number**, and what the Manager
needs to change to accept our loader. The variant code below comes from ZZtaii's Slotsloader fork (1.10.0, MIT);
the Replace-original record follows the Manager's own `replace-state.json` (ZZtaii).

## Contract number

| Where | Field | Value |
|---|---|---|
| `modinfo.ini` of `SF6_SlotsLoader_v*.zip` (the component that ships `reframework/plugins/SF6_CostumeSlotsNative.dll`) | `SlotsloaderContract=` | `2` |
| `modinfo.ini` of `SF6_ModSuite_AllInOne_v*.zip` (it ships the same plugin; `make_bundle.py` copies the Slots Loader's value) | `SlotsloaderContract=` | `2` |
| `reframework/data/SF6_Costumes_Data/variants.json` (written by the loader) | `"contract"` | `2` |

All three come from `MANAGER_CONTRACT` in `loader_core.cpp` (the packaging scripts read it there). The number goes up
only when the loader changes something the Manager relies on; a loader with contract `N` keeps every promise of
contract `N - 1` unless this page says otherwise.

### Contract 1 promises

1. **`variants.json`** in `SF6_Costumes_Data`, written whole (temporary file, then renamed over) at every launch
   that rebuilds the costume pak, and on the launches that find no mods:
   `{ "generated", "loader", "contract": 1, "runtime_options": "off"|"variants"|"on", "archives": [ { "source",
   "fighter_dir", "variants": [ { "label", "enabled", "slot" } ] } ] }`. `source` is the mod's path below
   `reframework/costume_mods` with `/`, as in `outfits.json`; every variant is listed, on and off, in the loader's
   order; `slot` is `"Outfit V"` for a built variant, else `null`. Only mods put in `costume_mods` are listed
   (not Fluffy paks, not mods read from Fluffy's own archives, not the game's loose files).
2. **`variant_choices.json`** (written by the Manager) is read at every launch:
   `{ "version": 1, "archives": { "<source>": { "<label>": false } } }`. Only `false` turns a variant off;
   sources compare case-insensitively with `\` and `/` alike, labels exactly. A variant turned off gets no outfit
   and no registry record (its number is free again); its files stay out of the pak unless a variant that stays on
   uses them. The variants turned off are part of the rebuild fingerprint (changing them rebuilds the pak at the
   next launch; with every variant on the fingerprint is the one of a loader without choices). A malformed file
   turns nothing off and logs one WARN; the loader never writes it.
3. **New outfits are numbered after the highest number in use** for their fighter (a later install is listed
   last instead of filling a gap a removed mod left); gaps are filled only once the last reserved number is taken.
   An outfit already in `registry.json` keeps its number (saved choices, colours, replays name outfits by number).
   After a build that had to leave a damaged pak or archive out, `registry.json` has a `"held"` list beside `"slots"`, with the same
   fields: numbers kept for outfits that are not in the pak now. Nothing else reads it; the next build with every mod readable drops it.
   **What the game shows** (loader `2026-11-07-outfit-labels`): the text of an extra outfit in the game's own lists is its mod's
   label (`outfits.json`'s `label`, without control characters and `<` `>`), through one name message per slot in the pak's
   `fightercostumemessage.msg.21`; "Outfit V" when it has none. Only that text changes: `slot` here, `outfits.json`'s `name`,
   `registry.json` and the numbers stay as they are, and a slot still travels as its number. In Manager mode that text
   (and `outfits.json`'s `label`) is the name the Manager gave the outfit in `manager_names.json` when it gives one
   (contract 2, "names given in the Manager").
4. Unchanged files the Manager already reads: `outfits.json` (`source`, `name`, `label`, `left_out`, `pak`) and
   `registry.json`'s `"fingerprint"` (emptied by the Manager to force a rebuild).
5. **`outfits.json`'s `"loose_files_kept": true`** (added after Slots Loader 1.16.3; the key, place and meaning of
   ZZtaii's Slotsloader fork 1.10.9: top level, right after `"loader"`). Written by every build: the costume pak
   never covers a loose game file with an outfit's copy (a mod-only file an extra outfit shares at a path outside its
   slot, which a Replace-original install also put in the game's `natives` folder, is left to that file), and a
   replacement installed, changed or removed at a path the pak depends on rebuilds it at the next launch (the
   fingerprint walks `natives/stm/product/model/esf`; the other paths are listed in `loose_probes.tsv` beside the
   registry). A launch that rebuilds nothing leaves `outfits.json` as the last build wrote it, so a pak an older
   loader built is never reported this way. A missing key means `false`; no contract change.

### Contract 2 promises

Everything of contract 1, and:

6. **Manager mode** (`common/manager_mode.hpp`): when the Slotsloader Manager installed this loader, the loader and the
   plugin behave as the Manager's own Slotsloader fork (1.10.9) does. The loader knows it from
   `reframework/data/SF6_Costumes_Data/manager_installs.json` (written by the Manager since 1.0.9): an enabled mod of
   that list holds `reframework/plugins/SF6_CostumeSlotsNative.dll` at the size the plugin has on disk and, when the
   entry gives a `sha256` (the Manager writes one for every file), with the SHA-256 the plugin has on disk. A list
   without `sha256` (an older Manager) is read by the size alone, as before. The plugin is hashed only when an entry at
   its size gives one. Installed any other way (by hand, by Fluffy Mod Manager, or over the Manager's install), the
   plugin is not listed at its size and SHA-256, and nothing of this applies. One case cannot be told apart: a plugin
   put back by hand that is byte for byte the one the Manager installed (the same release) matches its entry, and the
   game stays in Manager mode until the Manager's list or the plugin changes. Whenever the list is there, the loader's
   log says in one line what decided: `Manager mode: installed by the Slotsloader Manager (manager_installs.json: the
   plugin's size and sha256 matched)` (or `the plugin's size matched, the list gives no sha256`), else
   `manager_installs.json: the plugin is listed at its size, but its sha256 differs: normal mode (not the Slotsloader
   Manager's install)` (or `is listed at another size`, `is not listed`, ...). Without the list nothing is logged (the
   log is as it always was). The plugin's log (`costumes:`), the updater's and Report a bug's say the same. In Manager
   mode:
   - outfits come from `reframework/costume_mods` only: no Fluffy Mod Manager discovery, no loose `natives` files and no
     other patch paks as outfits (they are still read as the game's files). `reframework/costume_mods_nsfw` is neither
     read nor made, as under the fork, which had no such folder; mods someone put there give no outfit, and the log says
     how many. So no outfit is NSFW in Manager mode, and the plugin never adds the "Display NSFW Outfits" row;
   - one outfit per variant of a modular mod (`variants.json`'s `"runtime_options"` is `"off"`), each switched by
     `variant_choices.json`; no in-game costume options (a `costume_options.json` a build in normal mode left is removed:
     it names the same pak, so the plugin would use it);
   - more than three add-ons of one outfit, each a complete outfit (its own body mesh) naming it in `AddonFor` and all
     replacing the same files, are one variant each ("main + add-on"), however many there are (fork 1.10.5, MIT; Ingrid
     C1 Barefoot Stockings v2: the main and five outfits); other add-on sets keep the limit of three ("too many to
     combine": the main alone);
   - a costume put in one sub-folder with add-ons that replace no same file (each its own archive or folder) gives one
     outfit per add-on and one with all of them, up to three add-ons, each its row in `variants.json`; "only the complete
     outfit", and "handled together", belong to the runtime options;
   - options that hang from a menu entry which itself names a complete option of the mod (a group of material sets with
     `AddonFor=<the group>`, the group a `Dummymod` entry with `AddonFor=<the outfit>`) are a choice for that outfit: one
     variant each ("outfit + option"), after the outfit's other variants, which keep their rows and numbers, then one
     with each combination of the outfit's other add-ons ("outfit + add-on + option"; not with an add-on that replaces
     a file of the option, and none past fifty variants). As a
     modular mod of their own such options have no body mesh, so they made no outfit and were dropped ("an add-on mod,
     not used"), under the fork too. Only then: a group whose options make outfits as a modular mod is read as before.
     The menu entry may also hang from an add-on of the outfit (`AddonFor=<an add-on>`, that add-on `AddonFor=<the
     outfit>`): its options are a choice for the outfit too, each made with that add-on unless it replaces every file
     of it;
   - **in-game options, only when asked for**: the plugin's `settings.json` key `"menu_outfit_options": true` (written by
     the Manager; a file without the key, or with any other value, changes nothing) keeps every outfit, number, label and
     `variants.json` row of the lines above (the variants of more than three complete add-ons that replace the same
     files included, and an outfit with too many add-ons to combine whose add-ons cannot be options: the outfit alone,
     as without the key) and stores, with each outfit, the options of its own mod for the in-game
     options menu (`costume_options.json`, `"layout": "variants"`; `variants.json`'s `"runtime_options"` is
     `"variants"`): the options of a modular mod, the add-ons of an outfit, and the options of the choice above, which
     then make no variant of their own (one choice per menu entry; options of several entries that replace a same file
     are one choice). Nothing of a mod goes on another mod's outfit or on a game outfit: no retouch, subset, merge or
     add-on placement. Turning the key on or off rebuilds the pak once. Two rules of the base copies (what "None" or
     "Off" goes back to) differ from the normal mode here: a material file is taken as a base copy when the textures
     it names are files the mod ships in a named folder of the fighter (`esf016/goth/...`: written into the pak after
     the slots, so the check did not find them yet); and where a path has no file of the outfit and no row in the
     game's pak but a loose file in the game's `natives` folder (the Manager's Replace original turns the row off and
     puts its file there), that loose file is the base copy, watched by content like the other loose files;
   - **added parts as in-game options** (only with `"menu_outfit_options": true`; without it the file below is not
     read and nothing changes). The Manager's "Add to outfit" copies the files of other mods ("parts") into an outfit's
     own folder, so the folder alone no longer says which file came from where. For the outfits that have parts the
     Manager writes `SF6_Costumes_Data/manager_parts.json`, whole (temporary file, then renamed over), and removes it
     when no outfit has a part:
     `{ "format": "sf6-manager-parts-1", "outfits": [ { "source": "<the outfit's path below reframework/costume_mods,
     with />", "base": "<folder>" | null, "parts": [ { "id": "<8 hex digits, the same for this part at every
     rewrite>", "name": "<shown in the menu>", "on": true|false, "dir": "<folder>" } ] } ] }`.
     Folders are given relative to `SF6_Costumes_Data`, with `/`, and lie below `SF6_Costumes_Data/manager_parts/`.
     A part's `dir` holds every file of that part, whole, at the path it has in the outfit's folder
     (`<dir>/natives/stm/...`), whether the part is on or off. `base` holds the outfit's own file for each path where
     a part that is on replaced a file of the outfit (only those paths; null or missing: no such path). `parts` is in
     the order the Manager applied them (a later part wins a path). What holds: the outfit's folder is the outfit's
     own files with the parts that are on laid over them in that order.
     The loader keeps the outfit as it is (number, label, `variants.json` row, what it wears by default: the parts that
     are on) and offers every listed part as an option of that outfit in the in-game menu, by the rules of an outfit's
     add-ons: On / Off each, parts that replace a same file one choice with None; a part that is off in the Manager is
     an option that is off by default. A part that cannot be offered (a file for another costume folder, a listed
     folder or file that is not there) is left as the folder has it, and the log says so. The file and the folders are
     part of the pak fingerprint while they are read.
     As the loader reads it: only an outfit whose `source` is a folder of `costume_mods` with one option (one `natives`
     tree) that makes an outfit of its own; a part's `id` is letters, digits, `-` or `_` (32 at most), one per part of
     the outfit, and is the option's `"folder"` in `costume_options.json` (the option's id is made from it, so a
     player's choice follows the part through a new name or place in the list); `"on"` is `true` or `false` and `"dir"`
     is given; a listed folder without costume files counts as not there (`base`: null when no path needs it). Before
     anything is offered, the rule above is checked against the outfit's folder: each file of a part that is on, unless
     a later part that is on has the same path, must be in the folder at the same size and with the same last-write
     time (the Manager copies a part's files into the folder with File.Copy, which keeps the date, so the two are
     equal; a texture swapped in the folder by hand at the same size then no longer counts as the part's). A listed
     folder that is, or holds, a junction or a link is not read (counts as not there), and the fingerprint's walk of
     the folders does not follow one. One of these not met leaves that whole outfit as its folder has it, with one
     log line; the other outfits of the list are not concerned.
     Of several parts that are on and replace a same file (one choice), the one applied last is the choice's default
     in the menu; the others are listed there, not selected, and the folder still holds their files where the later
     part did not replace them, so the outfit itself is the same. The fingerprint holds what the list says (not its
     bytes or date: the same list written again rebuilds nothing) and path, size and date of the files under the
     listed folders;
   - **old mods' textures** (28/12/2026). The game keeps most textures of its fighters in two halves, and the header at the texture's own path decides
     what shows (tested in the game, 28/12/2026): a small half (bit 0 of byte 28 set) brings up the sharp one under `streaming/`, a whole
     texture shows as it is, up close too. So an outfit's whole texture gets no sharp half in its slot: nothing would read it. A whole texture
     that is the game's own picture, byte for byte, at a lower resolution than its sharp half (256 pixels or more) is replaced by the game's
     pair (`game_own_texture`; the Manager does the same for Replace original, `TextureHalves.cs`). A texture the mod ships
     outside `product/` (`natives/stm/zssSuit/...`) is taken for the slot when one of its material files names it and the game has
     nothing there (`take_loose_textures`; before, only textures under `product/`);
   - **textures in a folder of the mod's own** (28/12/2026). Many mods keep textures in a folder of the fighter the game does not have
     (`esf009/tfd/01/...`, `esf016/008/01/...`). They stay at that path, written once, from the first mod that has it: two outfits of
     one mod with other options showed the first one's pictures, and an outfit beside a Replace original of the same mod showed the
     replacement's. Where another outfit of the build or a loose file of the game folder has the same path, the slot now gets its own
     copy (`<slot>/tfd/01/...`) and its material files name it (`named_tex`). A file two outfits share is still in the pak once;
   - **textures nobody ships** (28/12/2026). A material file of a slot that names a texture found nowhere used to give the whole part back
     to the original costume (the game waits for such a texture forever). Now each gets a stand-in and the material is bound to it
     (`fill_missing_textures`), in this order: the mod's file of that very name in another folder; the mod's file beside it that is the
     same picture by name (`esf009_002_01_Body_1_CMASK` for `esf009_001_01_...`, `toptfd2_ALBD` for `toptfd_ALBD`), unless the material binds
     that one elsewhere; the game's own file of that name (`esf028/C01/00/esf028_000_00_Eye_ALBD` is the game's in `esf028/000/00/`); the
     mod's in another folder; the game's of another costume of the fighter, not for clothes; another installed mod's of that very name
     for the fighter, when it has two or more of them (an add-on worn without its main file); what the game binds there to show nothing.
     All or none: with one that has no stand-in the part is rebuilt as before. Files that come into the slot are in its `fill/` folder. The
     log names each. `SF6-FILLS-TEXTURES-1` in the DLL tells the Manager, which then asks for no texture pack for an extra outfit;
   - **the face file nobody ships** (30/12/2026). A face's material also names a small file that is no texture (`FacialBlend_UV.gpbf`,
     where the wrinkles go). robhal's swaps name it in the texture pack's folder too, and without the pack that link led nowhere. It is
     bound (`fill_missing_buffers`) to the mod's own file of that path or name, else the game's of that name
     (`esf028/C02/00/esf028_000_00_FacialBlend_UV` is the game's in `esf028/000/00/`), else the one the game binds to a face without
     wrinkles. A link that finds its file, an installed pack's too, stays as it is;
   - **a part in a folder of the mod's own** (31/12/2026, every mode). A costume scene can name a part in a folder no costume has
     (`esf013/ino/02/esf013_000_02.mesh`): those files are the outfit's whatever their names, loaded from that path. When another mod or a
     loose file has different ones there, the outfit keeps the game's part, and the log says `has different files in that folder`;
   - **texture tables with levels left out** (28/12/2026, every mode). A texture whose table has wrong sizes for its small levels and
     names fewer levels than the file holds is repaired when the levels down to 1x1 fill the file exactly (`texture_mip_check`);
     before, the part that used it was replaced by the original costume's;
   - **an outfit's own effects** (28/12/2026). The effect files (`natives/stm/product/vfx/...`, and the textures, materials, meshes,
     UV sequences and curves outside `product/model/` they name) in the folder of an outfit are shown by that outfit alone: the mod's
     own, or a VFX mod's the Manager's "Add to outfit" put there. Nothing goes at the game's paths: the slot's scene names private
     copies (`_vfxslots/<key>/`, made as for `reframework/vfx_mods`, `stages/loader/vfx_mods.hpp`) of the effect containers that reach
     a file of the mod. One copy per set of files, however many outfits have it. Effects only the common fighter scene names (hit
     sparks) stay the game's. Effect textures alone that the outfit's own materials name are its model's, not effects. An option of a
     modular mod that holds effects alone is not used (it has no costume file); in an outfit the Manager puts together they lie in
     its one folder. No in-game option switches them, and the Manager leaves a part with effects alone out of
     `manager_parts.json`. The loader's DLL holds the text `SF6-OUTFIT-EFFECTS-1`: one without it ignores these files, as every
     install that is not the Manager's does;
   - **names given in the Manager** (any layout). The Manager writes `SF6_Costumes_Data/manager_names.json`, whole
     (temporary file, then renamed over), UTF-8 (a BOM allowed), and removes it when nothing is renamed:
     `{ "format": "sf6-manager-names-1", "sources": [ { "source": "<path below reframework/costume_mods, with />",
     "outfits": { "<variant label>": "<name>" }, "groups": { "<group name>": "<row title>" }, "options": { "<option id
     or folder>": "<name>" } } ] }`. `source` compares as in `variant_choices.json`; a variant label is matched exactly
     as `variants.json` lists it, a group name exactly as `costume_options.json`'s `mods[].groups[].name`, an option by
     its `id`, else its `folder` (an added part's folder is its part id). A name is cleaned like a label (valid UTF-8,
     no control characters, no `<` `>`, trimmed); an empty or non-string value is ignored. What changes is only what
     the game shows: the outfit's text in the game's lists, `outfits.json`'s `label` and the slot's `label` of
     `costume_options.json` (the menu's header) are the given name; a group or option given a name gets `"shown"` in
     `costume_options.json` and the menu shows it. The outfit's id, number, `variants.json` label, the options' `key`,
     `name` and `id`, saved choices and variant choices stay as they are. What the file names is part of the pak
     fingerprint (not its bytes: the same names written again rebuild nothing); no file, or one that names nothing,
     adds nothing to it. Another format or no JSON: one WARN, the mods' own names. The log lists each renamed outfit
     and each name that matched nothing in the build;
   - **World Tour masters** (any layout). The Manager writes `SF6_Costumes_Data/manager_masters.json`, whole, UTF-8, and removes
     it when no master is given an outfit: `{ "format": "sf6-manager-masters-1", "masters": [ { "fighter_dir": "esf004",
     "source": "<path below reframework/costume_mods, with />", "outfit": "<variant label>" } ] }`, one entry per fighter.
     `source` and the label compare as in `manager_names.json`; a mod with one outfit for that fighter is taken whatever its
     label. Or one of the game's own outfits, which every install has the files of: `{ "fighter_dir": "esf004", "costume": 3 }`
     (its number: 1 = Outfit 2, 4 = DriveTech); a pak is then made without any extra outfit too. That fighter's World Tour master wears the outfit: its prefab
     (`product/model/npc/prefab/npc0 l/npc0<number>_00.pfb`, Outfit 1's look; the second look is left alone) is made at each
     build from the game's own, under a replacement too, by naming the files the outfit's match scene names (models, colours,
     chains, cloth), the skeleton of the fighter prefab that scene starts from (a costume can stand on another fighter's) and, part by part, the
     joint files and the Havok cloth the match gives it: entries the master's prefab lacks are added, ones the outfit has not are taken out
     (`master_rsz.hpp`; a prefab it cannot write again byte for byte is left with its own entries). One of the game's own outfits under a
     replacement is read as the replacement has it. Without a choice for a fighter one case is made too: a replacement of Outfit 1 whose match
     scene stands on another skeleton (Sakura as Ryu Outfit 1) and that brings no prefab for the master; the master is made from that scene, and
     the fingerprint holds the replacement (`find_swapped_masters`). A name of another length than the prefab's (Luke's materials, some of his
     chains) is given as a copy of the file under a name that fits, one the game has not. The prefab is the one file written at a path of the game's for an
     outfit, and only when asked; Outfit 1 and its replacements are untouched. `outfits.json` marks the outfit
     `"world_tour_master": true`. A choice whose outfit is not in the build, or a master that cannot be made, keeps Outfit 1,
     with a line in the log. What the file names is part of the pak fingerprint. The DLL holds the text
     `SF6-WORLD-TOUR-MASTER-2`; one without it ignores the file;
   - **a costume options choice per outfit** (one outfit per variant): the outfits made from one mod each keep their
     own choice. In `costume_options.json` such an outfit's `mod` is `<the mod's key>#<its variant's label, lower
     case>` (the label `variants.json` gives it, its path below `costume_mods`: the same through a mod update), with a
     `mods` entry of that key (the mod's groups and variants); `costume_choices.json` saves under it. Each outfit
     starts on its own variant's options, and a change on one never dresses the others. Choices saved under the mod's
     own key before are not read for these outfits. A mod with one outfit, a game outfit given options and the
     one-outfit layout keep the mod's key, as outside Manager mode. A mod's outfits are counted from its `variants.json`
     rows, the ones `variant_choices.json` turns off included: turning every variant but one off leaves that one on its
     own key and choice;
   - no NSFW detection by keywords;
   - a modular mod with one menu level ("01 Main files" and its options) keeps the fork's variant labels, made from its path
     below `costume_mods` (`Ryu/Sakura as Ryu C1.zip/01 Main files - Sakura as Ryu C1 - Combined hair`, not `Sakura as Ryu C1 -
     Combined hair`): `variant_choices.json` names a variant by its label, and one turned off under the fork stays off;
   - the game checks for no update of the suite (`updater/README.md`, The Slotsloader Manager's installs): nothing is fetched
     from inside the game unless `state.json` says `"check_in_manager_mode": true`;
   - character-swap repairs (ported from fork 1.10.4, MIT, `costumes/loader/swap_repairs.cpp`) while an empty
     `swap_repairs.txt` is in `SF6_Costumes_Data`. The Manager has no switch for it since 1.0.15: it writes the file at
     its start, at every refresh and when it installs the loader, as soon as that folder exists. Its coming or going
     rebuilds the pak;
   - plugin: slots made from Outfit 1 or DriveTech are always shown, and the owned-outfit check is off while the
     Manager's opt-out marker is in `reframework/data/SF6_CostumeSlots_data` (`plugin/src/manager_marker.hpp`).
   A change of mode rebuilds the costume pak once.

   - the costume pak is built again after a game update that the base pak's size and date do not show (ported from fork
     1.9.5, MIT): the fingerprint also holds a digest of the game's executable (size, date, first 4 KiB), of
     `re_chunk_000.pak`'s index (its path-hash fields left out: a mod manager turns rows off and on there), of
     `vanilla_costume_index.tsv`, `static_meta.json` and the static files it names, and each DLC pak's date beside its size;
   - each of the plugin's additions to the game's menus can be left out, by a key of its own set to `false` in
     `reframework/data/SF6_CostumeSlots_data/settings.json` (read at start; a key that is not there means shown):
     - `menu_outfit_names`: the mods' names in the costume lists, and their scrolling. The loader reads the same key and keeps
       each slot's "Outfit V" name in place of its mod's label (a change rebuilds the costume pak once);
     - `menu_fighter_settings_name`: the outfit's name on Fighter Settings;
     - `menu_online_outfit_row`: Options > Interface > Other Settings, "Outfit Others See";
     - `menu_title_screen`: the "Title Screen Selection" section and the "Skip intro screens" row;
     - `menu_interface_packs`: the "Interface Packs" section and its editor;
     - `menu_replay_settings`: the Replays menu's settings tab.

     `"menu_additions": false` leaves out every one of them whose own key is not in the file. The "Display NSFW Outfits"
     row of that place has no key: it is never added in Manager mode. The stage select is not
     concerned; `online_outfit` is still read from that file (as without the Native Core; `"Outfit 1"` to `"Outfit 4"`,
     `"DriveTech"` or `"Random"`, any other text is Outfit 1, and so is an outfit the account does not own; Outfit 2 to 4 and Random need a plugin that
     holds the text `SF6-OTHERS-SEE-OUTFITS-2`, an older one takes them as Outfit 1; `online_outfit_chances`, five numbers 0 to 20 for Outfit 1 to 4 and
     DriveTech: how often Random draws each, 0 never, a missing one 1; `resend_profile`, missing: on with Random, else off: the plugin's README), `title_pack`
     and `skip_intro` by the loader at the next launch, so the Manager can set them from outside the game. Not checked in the
     game yet: the interface packs' choices (`ui_choices`) with the section left out.

   - nothing of the game is written back at its own path (fork 1.9.4, MIT): no original is "restored" into the costume pak,
     and neither a mod-only dependency nor the texture repair writes at a path of the game's own index, even when a
     replacement turned that entry off in the base pak. The pak holds the slots' own files, the mod-only files at paths the
     game does not have, and the tables the loader builds. A replacement installed later is never covered by it;
   - a loose game file the build depended on is watched by content as well as by size and date (fork 1.10.9's digest, kept in
     `loose_probes.tsv`), the files below `model\esf` and the loose colour files a slot took included: a replacement put back
     with the size and date it had still rebuilds the pak;
   - a mod's own scene that is another layout of the outfit (another fighter's body, another number of model parts) is used
     whole even when it names a file found nowhere, as the fork takes it (1.10.3): Swimsuit Sakura as Ryu C2 names
     `sakura_001_01_havok.user`, which it does not ship, and was sent back to the game's scene, on Ryu's skeleton. The
     game-version check of such a scene is unchanged;
   - an extra outfit is the game's own outfit plus what its mod ships, whatever replacement is installed over that outfit
     (`own_find`, `detach_from_replacements`). The game's own file of a path is the base pak's row (or a DLC pak's), else
     the row a replacement's file turned off, and that row is never guessed from the path alone: a replacement's file must
     sit at that very path in the game's `natives` folder (a file only a mod names, a streaming twin the game never
     shipped or a file of a DLC that is not installed has nothing under it), a file one of the game's patch paks holds is
     never looked for, and a streaming twin is taken only with its texture. Which row: the table is sorted by hash and a
     turned-off row keeps its place, so the rows turned off between two rows of the table are those of the replacement
     files whose paths hash between the same two, in the same order. Every way to give each of those rows one of those
     files in order, the row starting like a file of that kind (`read_head`: the first bytes, a big file is not unpacked),
     is tried, and the path gets the row every way gives it; as many files as rows, the usual case, is one way. No answer
     (two ways that differ, fewer files than rows there, a DLC pak with turned-off rows there too) leaves the slot on the
     replacement's file, as before, and the log names it. The log also says how many rows are turned off and, as a
     `WARN`, how many of them no file of the `natives` folder accounts for (none on a healthy install). With one such row
     anywhere the folder is not the whole story (that row and a file a replacement adds beside it would pass for a file
     and its row): nothing is read from turned-off rows at all, and the extra outfits follow the replacements as before. The lookups of a game file for a slot go through it (parts, materials, textures,
     colour files, physics, the scene). What a slot still names at a game path of its fighter's model folders whose row a
     replacement turned off (a part its mod does not ship, a texture the game's material names, a chain) comes into the
     slot from that row under its own name, only the folder changed, and the references follow in place, same length; the
     wind and pose chains the scene names take the slot's number in their name. The weapon list the scene names
     (`battle_ud/<fd>vNN_model_parts.user`, the only place the costume names its weapons and props) is followed too: when
     a weapon file it names comes into the slot, the slot gets its own copy of the list in `battle<NNN>/` and the scene names
     it (`slot esf028/014 (...): the weapon list comes into the slot with them (...)`; before, an extra outfit that ships no
     weapon wore the weapon of a Replace original mod, "Mai - High Priestess" on Mai Outfit 2). A pak built before this is
     built again once, in Manager mode only (`;manager_mode11` in the fingerprint, in place of `;manager_mode10`). A path the slot keeps at the game's path
     while its row is on is kept as `s` below: a replacement installed over it later builds again. Not covered: a
     replacement installed as loose files only (its row stays on), files outside the fighter's model folders that do not
     carry the outfit's name (animations, effects, sounds), and a file whose turned-off row cannot be told, which the log
     names (`WARN: slot ... reads ... from a replacement installed over the game`). The log says per slot what was taken
     (`slot esf032/010 (...): 7 files of the game taken into the slot from under replacements installed over the game`)
     and how many files were read from turned-off rows. A pak built before this rule is built again once, in Manager mode
     only (`;manager_mode9` in the fingerprint; `LOADER_PAK_ID` and `LOADER_META_ID` are kept, so nobody else rebuilds).
     `SF6_COSTUME_TEST_FOLLOW_REPLACEMENTS=1` builds as before, for tests, and `SF6_COSTUME_TEST_OWN_DEBUG=1` logs each
     lookup under a replacement with how it was decided;
   - two mods with the same file names and sizes (one content id; the second by path gets an id of its own) each give
     their outfit their own name: the first no longer shows the name of the last one read (two colour tests of one
     costume were both listed under the second's name). The normal mode makes two outfits of them too and names them
     the same way. A pak built before this is built again once (`LOADER_PAK_ID` `2026-12-08-own-names`; `;manager_mode10`
     in the fingerprint, in place of `;manager_mode9`);
   - the costume pak in place is kept after a replacement is installed over the game, or removed, when no outfit was built
     from the files it touches (as ZZtaii's Slotsloader fork keeps it). The Manager's "Replace original" turns rows of
     `re_chunk_000.pak` off, puts its files in the game's `natives` folder and writes `manager_installs.json` again; the
     fingerprint of every other install sees all three (the base pak's date, its walk of `natives\stm\product\model\esf`,
     the list's date) and builds again each time. In Manager mode those three are not in the fingerprint, and the fork's
     rule takes their place. Each build keeps what decides in `game_lookups.tsv` beside the registry, and the next launch
     asks again from the base pak's index, which is read for the game-inputs digest anyway:
     - `s`, the colour files a slot took from the game (the fork's `game_colours.tsv`) and the game files a slot reads
       at their own path (the rule above): a replacement installed over one, or removed, builds the pak again, since the
       slot holds a copy of that file or would read the replacement's. The loose colour files a slot took and
       the mod-only dependencies left to a loose file are watched by content (`loose_probes.tsv`), as before;
     - `e`, the files the slot check and the swatches asked for, kept as "the game has it, as a row of the base pak or
       as a loose file": a replacement of one keeps the pak, the file gone altogether (or one that was nowhere
       appearing) builds again. The other loose paths a build only looked up (the files a mod's scene names, say) are
       kept in `loose_probes.tsv` the same way, as `there` or `none`, without reading the file: a replacement over one
       keeps the pak, the file going away builds again, and so does a file appearing at a path where the build found
       none (a replacement installed at a path a build only looked up rebuilds once). Only the loose files a build took
       content from (the colour files above, the mod-only dependencies left to a loose file) are read and hashed at
       launch;
     - `f` and `o`, every other question the build put to the base pak's table: kept for the log only. The launch says
       how many are answered differently now and keeps the pak. The first 300 of each are kept, with a `c` line giving
       how many there were; the line then says how many of those kept differ.
     The log names the first files when the pak is built again. What the rule accepts, as the fork did: a slot holds what
     it was built with. An outfit made while a game file was there keeps its copy of it (the material file a mesh-only
     mod is given, a scene) after a replacement is installed over that file, and one made while the replacement was
     installed refers to the replacement only for the files the rule above does not cover; the slot check's verdict, its repairs and the swatches are those of the last
     build. Any rebuild brings everything up to date. The base pak's size, header and index (path hashes left out) are
     still in the game-inputs digest, so a game update rebuilds;
   - Report a bug (`report_mod.dll`, when it is installed) stays off: `"report_a_bug": true` in the same `settings.json` turns
     it on (read at start).

   Outside Manager mode none of the above applies: the fingerprint, the menus, the updater and Report a bug are what they were.

   The fork's other loader fixes of 1.10.6 - 1.10.9 (a scene or colour file read from its turned-off entry, an outfit's
   own colour list, donor colour files following the slot, promise 5) and its Opponent Outfit Settings summary (done
   in the plugin, no Lua script; with or without SF6 Native Core) apply in every mode, Manager mode included.

What the Manager must keep doing for Manager mode: write `manager_installs.json` (with the loader's own files, their
sizes and their `sha256`), `swap_repairs.txt` and its opt-out marker where it does now.

### Linked outfits: big textures kept once (Manager mode only, 25 Dec 2026)

An outfit folder the Manager installed can hold a list `.slots-linked`: its big textures that the mod in the user's library
gives back byte for byte. The loader builds as always. After a build whose pak and `pak_sources.tsv` are in place it empties
those files (the way it empties the archive cache: NTFS sparse, size, dates and the first 64 KiB kept). Later builds take their
bytes from the pak in place. The pak's entries are the same as without the list.

- `.slots-linked` (Manager writes, loader reads): ANSI, `\n`. `slots-linked-1|<source stamp>`, `source|<the mod's path, UTF-8
  as hex>`, then a line per file: `path\in\the\folder|size|FILETIME|sha256|crc32`. Only `.tex.` files of 1 MiB or more. A
  file whose size or date differs from its line is an ordinary file. Only mods inside the user's library folders are listed.
- The loader empties nothing of an outfit whose mod is not at that path as the stamp says it (`file:<size>:<ticks>`,
  `folder:<files>:<bytes>:<latest ticks>`), and no file whose first 64 KiB differ from what the pak holds (a texture it
  repaired on the way).
- `.hollow` (loader writes): the files it emptied, a lower-case path per line, written before the first one is emptied. A file
  listed there and still whole is harmless. When a list is lost, a file with no data after its first 64 KiB counts as emptied.
- An emptied file is only ever read from the pak. When no list maps the pak in place, no build runs and the pak stays. When
  the pak does not hold a file's bytes, the outfit is left out of the build and named in
  `SF6_Costumes_Data/linked_needs_restore.json` (`{"outfits": [{"source", "why"}]}`); the file goes once nothing is missing.
- An emptied texture that no slot uses for a while stays in the pak under a private hash.
- The Manager puts files back with their size and dates, under `Local\SF6_SlotsLoader_paks` (the lock of a build): from the
  pak by `pak_sources.tsv`, checked by SHA-256, else from the library. It does so before it moves, copies, disables or
  changes an outfit, before the mod leaves the library, and before it removes the costume pak. A pak with the only copy of a
  file is not removed.
- A loader reads emptied files when `amd_ags_x64.dll` has the text `SF6-LINKED-OUTFITS-1:`. The Manager puts every file back
  before it installs, restores or turns on one without it. To such a loader the lists mean nothing.
- Outside Manager mode nothing is emptied. Files already emptied are still read from the pak. An outfit moved to
  `costume_mods_nsfw` meanwhile is left out of the build.
- A moved game folder changes nothing: the pak's list is read by the path after `reframework\costume_mods\`.
- When the pak is gone and only left out outfits remain, `registry.json` keeps its slots (their numbers) and no possession.

Under Wine and Proton (Linux, 30 Dec 2026) the same lists hold, and the emptying differs:

- A file cannot be emptied in place there. The loader writes `.hollow.new` in the outfit's folder (the first 64 KiB, then the text
  `SF6-EMPTIED-1|<size>` and a line end, then a hole up to the same size, the same dates), checks it, and renames it over the
  texture. The texture is whole or emptied at every moment. A left over `.hollow.new` holds nothing of the user's: no build takes it
  for a texture, and the next one deletes it.
- That text is how an emptied file is known when the lists are lost. No size, date or attribute tells it from a whole one there. The
  loader looks for lost lists before a build too, so that the new pak keeps the bytes of textures no slot uses.
- A file `.hollow` names is emptied when it has that text, or when nothing but zeros comes after its head (emptied by Windows). Its date
  doesn't matter: a copied game folder has others. With another date the outfit is left out, and the pak keeps the bytes for the Manager.
  A black texture of the user's looks the same: the Manager puts nothing over a file without that text whose head isn't the original's,
  and takes it out of `.hollow`.
- Before the swap, every byte of the texture is compared with the pak in place, and the pak, `pak_sources.tsv` and `.hollow` are flushed.
- The loader tries a 1 MiB file first. On a drive that gives it real space (exFAT, FAT) nothing is emptied. A texture that is
  read-only, a link, or has a second name (hard link) stays whole.
- `SF6_Costumes_Data/linux_outfits.lock`: byte 0 is locked (`LockFileEx`, exclusive) by the loader for its whole run and by the
  Manager while it puts files back, changes lists or asks for a build; when the setting is turned off, from the first texture to the
  last list. SF6 and the Manager are in two Wine prefixes there, and a named mutex is known in one. The loader waits 20 s for it.
  Still held then: with emptied files in place nothing is built at that start, else that build empties nothing. The file itself stays.
  The stage pass runs before it is taken, so on Linux only the game may start a build.
- `<pak>.undo` is renamed to `<pak>.undo.done` and flushed before it is deleted (Btrfs may lose a deletion in a power cut). A left
  over `.undo.done` means nothing.
- The mark is read on Windows too, by the loader and the Manager, when nothing else tells of an emptied file (a folder copied there from
  Linux): the outfit is left out and named in `linked_needs_restore.json`. Outside the outfit folders such a file is not used.
- The two prefixes may have other ANSI code pages, and a copied folder has other dates. When `pak_sources.tsv` has no line for a file, the
  Manager looks for the same path below `natives` and the same size, and takes the bytes whose SHA-256 is the recorded one.
- A loader that empties there has the text `SF6-LINKED-LINUX-1` in `amd_ags_x64.dll`. An older one with
  `SF6-LINKED-OUTFITS-1:` reads emptied files by their lists and empties nothing.

In Manager mode the header of `pak_sources.tsv` names the game's paks by what the build asked of them, not by the base pak's
date: a Replace original install or uninstall changes that date, and the next build no longer reads every outfit again.

### What the Manager checks in the install (Manager 1.0.17, the download of 2026-11-06, source 0f2c7b1)

| The Manager | This loader |
|---|---|
| accepts a package whose plugin component's `modinfo.ini` has `SlotsloaderContract=` ≥ 2 (`KnownContract`) | `2` in the Slots Loader and all-in-one packages |
| skips a program at the package's top when the game folder does not have it, and refuses the package when it does (`SkippedProgram`, `ValidateDestination`) | the package ships `SF6_SlotsClean.exe`: Install stays off while a copy is in the game folder (one put there by hand; Fluffy Mod Manager removes its own) |
| counts the loader as installed and rebuilding (`Rebuilds`, `ToolStatus`): `amd_ags_x64.dll` over 200 KB, `amd_ags_x64_real.dll`, the plugin, `SF6_Costumes_Data\loader` | the package ships all four |
| recognises the costume pak by `natives/stm/sf6_costume_slots.marker` without the stage marker; one entry = placeholder | the stage slots have a pak of their own; placeholders as described in contract 1 |
| refuses to replace what the pak writes for itself: `esf.scn.20`, `fightercostumeuserdata.user.2`, `fightercostumemessage.msg.21`, `version_update/ver_NN_NNNN/esf.scn.20` (`IsSlotTable`), `charparam/esf/esfNNN/*.scn.20`, the model folders of `registry.json`'s `slots` (`fighter_dir`, `new_folder`) | exactly these; anything else in the pak is an outfit's copy of a shared path, left to a loose file (promise 5) |
| trusts the pak to leave loose files alone (`KeepsLooseFiles`): the installed version ≥ 1.10.9, else `outfits.json`'s `"loose_files_kept": true` | every Slots Loader from 1.16.4 does, and writes the key; the Manager refuses the older ones (contract 1) anyway |
| reads `outfits.json`, `variants.json`, `registry.json`, the run lines of `SF6_CostumeLoader.log` (history) | unchanged formats |

### Not in contract 2

- `variants.json` is not rewritten on a launch that rebuilds nothing (same as the fork).

## Replace original installs

With **Replace original**, the Manager writes a mod's files loose under the game's `natives/` (the PAK method
also turns off the matching rows of the base pak) and installs a mod's own `.pak` as the next
`re_chunk_000.pak.patch_NNN.pak`. Such a mod replaces the game's outfit: it is not an extra one. The Manager's
installs have priority, so the loader makes **no outfit** from them:

- a loose game file an enabled Manager mod installed (and still the same size on disk) is left out of the
  "natives" source, the way files Fluffy Mod Manager installed are;
- a patch pak an enabled Manager mod installed (same file name, and same size, else same SHA-256, when the
  record gives one: patch numbers get reused) is not a source of outfits; the game still loads it and the loader
  still reads it as a game pak;
- disabled mods, files missing from the game, files another tool wrote over since, and files the Manager released
  ("Keep current file", `Released[]`) claim nothing;
- the same mod also put in `reframework/costume_mods` stays an extra outfit (the user put it there on purpose).

The log says where the record came from, how many mods / files / paks it claims, and for each source left out
"`<mod>`: installed by the Slotsloader Manager (Replace original): no outfit". The record file is part of the
rebuild fingerprint: an install, uninstall or enable change in the Manager rebuilds the pak at the next launch.

### What the loader reads

1. **`reframework/data/SF6_Costumes_Data/manager_installs.json`** (requested from the Manager, format below). When
   it is there and readable it is the record, and nothing else is looked for. An unknown `format` or a file that
   does not parse logs one WARN and the loader falls back to 2.
2. Until the Manager writes it: the Manager's own **`Data/replace-state.json`** (`"Format": "sf6-replace-state-v1"`,
   ZZtaii's format, read as the Manager writes it), when its `GameRoot` is this game folder. The Manager is portable
   and leaves no pointer, so the folder is found the way the loader finds Fluffy: `SlotsloaderManager=` in
   `reframework/costume_mods/settings.ini`, else the folder found before (`manager_location.txt` in
   `SF6_Costumes_Data`), else a running Manager, else a search of Documents, Desktop, Downloads, the game folder and
   the one above it and each drive root (and their sub-folders named like a tool). From it the loader takes
   `Mods[]` (`Name`, `Enabled`, `Files[]` `Path` / `Sha256` / `Size`) and `Released[]`; `Paks[]` (the base pak
   stamps) is not used.

Neither file is ever written by the loader. Both are read only when the game folder has loose costume files or a
foreign patch pak (the only things a Replace-original install leaves).

### `manager_installs.json` (asked of the Manager)

Write it whole after every install, uninstall, enable / disable and priority change of a Replace-original mod
(temporary file in the same folder, then renamed over it), UTF-8 without BOM. Delete it, or write an empty `mods`,
when no Replace-original mod is installed.

```json
{
  "format": "sf6-manager-installs-1",
  "generated": "2026-10-20T21:00:00Z",
  "manager": "Slotsloader Manager 1.0.8",
  "mods": [
    {
      "id": "4f1c...",
      "name": "Gym Cammy",
      "installed_utc": "2026-10-20T20:58:12Z",
      "enabled": true,
      "files": [
        { "path": "natives/stm/product/model/esf/esf017/001/01/esf017_001_01.mesh.230110883",
          "sha256": "9b2e...", "size": 1843216 }
      ],
      "paks": [
        { "path": "re_chunk_000.pak.patch_004.pak", "sha256": "77aa...", "size": 3386324 }
      ]
    }
  ]
}
```

- `path`: relative to the game folder, `/` or `\`, any case (the same paths as `replace-state.json`'s
  `Files[].Path`). `files` holds the loose files, `paks` the patch paks the mod added (a patch pak listed under
  `files` counts the same).
- `size` (bytes) is what the loader checks; `sha256` is used for a pak only when `size` is missing. Both optional.
  The Manager-mode test (contract 2, promise 6) checks both for the plugin's own entry, and the updater for the main
  DLL of a package it would leave out.
- `enabled: false`: the mod claims nothing. Mods in priority order (first = the one whose file is in the game).
- `generated`, `manager`, `id`, `installed_utc` are for logs and support; the loader does not need them.
- A later, incompatible layout gets a new `format` string; fields may be added to this one freely.

## RuntimeOptions and what the Manager sees

**Change (after Slots Loader 1.15.1): the `RuntimeOptions=` setting is removed; the loader always behaves as `on`.** A
`RuntimeOptions=` line in `settings.ini` is ignored (the loader logs it once), so a Manager must not write it and cannot
select `off` or `variants`; `variants.json`'s `"runtime_options"` is always `"on"`. The table below describes the
layouts as they were when the setting existed; only the `on` row applies now. Nothing else of the contract changes.

`reframework/costume_mods/settings.ini`, `RuntimeOptions` (`docs/RUNTIME_OPTIONS.md`):

| Layout | Outfits | Variants listed | A variant turned off |
|---|---|---|---|
| `off` (the default of 1.13.0) | one per variant (as the fork) | one row per outfit, label = `outfits.json`'s `label` | its outfit is not built |
| `variants` | as `off`, options stored too | as `off` | as `off` |
| `on` (the default since 1.13.1) | one per modular mod / outfit with add-ons | the outfits `off` would make, with `off`'s labels; every row left on shows the one outfit as its slot | the one outfit wears by default the first row left on (same outfit number); every row off: no outfit |

With `on`, the Manager's choice only sets the outfit's **default options** (`costume_options.json`, `defaults`,
the files built into the pak). What the player picked in the in-game options menu (`costume_choices.json`) wins
over the default, as it always does. Because the labels are the same in the three layouts, choices made under one
layout carry over to the others. A mod made of a single outfit is one row (the Manager shows no toggle for it).
With `on`, a retouch (meshes and textures only, no material file: `RUNTIME_OPTIONS.md`, Retouches) makes no outfit:
it is an option of the outfits that wear its files and has no row in `variants.json`; a subset (a game outfit with
parts taken off: `RUNTIME_OPTIONS.md`, Merges) too. Outfits made one (`RUNTIME_OPTIONS.md`, Merges: versions of one
archive, outfits of several archives with the same meshes) keep their rows, each under its own archive's `source` and
with `off`'s label; every row left on shows the one outfit as its slot. The one outfit wears by default the first of
them (archive order) whose row is left on; every row off: no outfit.

Mods in `reframework/costume_mods_nsfw` (NSFW outfits, shown in game only while "Display NSFW Outfits" is on:
`RUNTIME_OPTIONS.md`, NSFW outfits) have no row in `variants.json` and are not turned off by `variant_choices.json`:
the Manager names sources below `costume_mods` only. Without that folder nothing changes.

## What the Manager needs to change

Accept this loader's package instead of refusing it as upstream (`LoaderCostumePak.IsUpstreamBuild`, used by
`ReplacePlanner.Prepare`) when its plugin component's `modinfo.ini` says `SlotsloaderContract=` 2 or more:

```csharp
// The loader says which Manager contract it implements (modinfo.ini SlotsloaderContract=N).
internal const int KnownContract = 2;
internal static bool HonoursContract(ModComponent c)
{
    string v; int n;
    return c != null && c.Metadata != null && c.Metadata.TryGetValue("SlotsloaderContract", out v)
        && Int32.TryParse((v ?? "").Trim(), out n) && n >= KnownContract;
}
// ReplacePlanner.Prepare: refuse only when !HonoursContract(plugin.Component) && IsUpstreamBuild(...)
```

Then, to give every Manager user this loader, the Manager's "Install Slotsloader" fetches this loader's release zip
(its pin) instead of the fork's.

At run time, `variants.json`'s `"contract"` tells which contract the installed loader honours (a missing field = a
loader before the contract). `VariantChoices.ReadReport` can keep ignoring it.

Second, for Replace original: write `reframework/data/SF6_Costumes_Data/manager_installs.json` as above. Until then
the loader reads `Data/replace-state.json` wherever it can find the Manager; a Manager folder it cannot find
(unusual place, no `SlotsloaderManager=` in `settings.ini`) means its Replace-original installs show up twice again.
