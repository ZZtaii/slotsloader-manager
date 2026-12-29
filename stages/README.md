# SF6 Stage Slots

Street Fighter 6 stage mods replace a stage: install a Training Room mod and the original Training Room is
gone until you uninstall it, and two mods for the same stage cannot live together. Stage Slots keeps the
original and every mod side by side: on the stage select screen, **UP / DOWN** cycles the focused stage
through its original look and each mod installed for it. The name, the preview image and the stage's
thumbnail in the list follow, the VS screen shows the choice, and the battle loads it.

Nothing is installed over the game's files: each mod's files are copied into a patch pak under names of
their own, and served in place of the original files only while that mod is selected.

## Install and use

Stage Slots is part of [SF6 Slots Loader](../README.md): it ships in the same `amd_ags_x64.dll` as the
costume slots (`build\amd_ags_x64.dll`, see *How it works*), plus the native plugin. It is in the releases since
1.9.0 as an **experimental** feature: the release archive puts every file below in place. You need REFramework
in `dinput8.dll` (without it the stage pak is built but nothing can be selected).

| File | Where |
|---|---|
| `build/amd_ags_x64.dll` (costume slots + stage slots) | game folder |
| `build/SF6_CostumeSlotsNative.dll` (native plugin) | `reframework/plugins/` |
| `stages/data/loader/stage_paths.txt` | `reframework/data/SF6_StageSlots_Data/loader/` |

Put stage mods **as downloaded** in `reframework/stage_mods/`: the `.zip`, `.7z` or `.rar` file itself, a
folder with a `natives` tree, or a `.pak`. Launch the game.

- Each option of a mod becomes one variant of the stage it changes. A pack covering many stages (Stage
  Lighting Overhaul: 24 options) gives one variant per stage and option.
- On the stage select screen, a stage that has variants shows its name between the UP / DOWN symbols of
  the device in use (keys on a keyboard, directions on a pad), the way the game's BGM selector frames its
  value. UP / DOWN changes the variant; the choice is kept per stage
  (`reframework/data/SF6_StageSlots_Data/state.json`).
- Names come from the mod's `modinfo.ini` (`name=`). A variant named like the stage itself (a lighting pack
  names its options "Bather's Beach") shows the pack name (`nameAsBundle=`) instead.
- Previews are made from the mod's screenshot (`screenshot=` in `modinfo.ini`, or the first image of the
  folder): a 4:1 band at 60% of the height, 2048x512, BC1 like the game's own. A mod without an image keeps
  the stage's original preview.
- The stage's thumbnail in the list at the bottom of the screen is the centre of that band (1:2, 128x256, as the
  game's own thumbnails). Every stage's thumbnail shows its selected variant, focused or not; the original look
  gives the game's thumbnail back. It needs SF6 Native Core 0.8.1 or newer: without it, the list keeps the game's
  thumbnails.
- Variants can change from one battle to the next without restarting the game.
- UP / DOWN works on the stage select screen of Fighting Ground > Versus, and only changes the look of the focused
  entry. A tile (see below) is an entry of its own after the game's stages: an arrow in the corner beside the last cell
  says there are more, RIGHT at that cell moves what the cells show, and the mirrored arrow beside the first cell says
  there are more on that side. Tiles over one stage whose names start with the same word are one entry with several
  looks, cycled with UP / DOWN. Random (R) draws among every entry, the extra stages included, then among that entry's
  looks; the cursor goes there and that look stays chosen. After a fight, the list opens on the stage fought.
- To remove a mod, delete its archive or folder: the stage pak is rebuilt at the next launch. Archives are
  unpacked once into `stage_mods\.cache` (as much disk space as their unpacked size, 120 MB for the lighting
  pack); that folder can be deleted at any time. After a rebuild, the unpacked copy of an archive that was removed or
  changed is deleted (the same for `title_mods\.cache` and `ui_mods\.cache`); only the loader's own folders there are
  touched, and a link is never followed. One that cannot be deleted is logged and tried again at the next rebuild.
- Without stage mods, no stage is changed and nothing is hooked.

### Tiles and variations (Battle Settings, Training and Replays), in test

Since 1.20.0 stage mods also show in the stage menus of **Battle Settings > Other > Stage Settings**,
**Training pause > Environment Settings > Change Stage** and **Replays > Settings > Stage Settings**. The classic
stage select screen (Fighting Ground > Versus) keeps its UP / DOWN, unchanged.

- The loader guesses what each mod is from the files it replaces. A **tile** is another stage built over a vanilla
  one (it replaces the stage's root prop scene, its arena mesh, ships collision, or adds 20 or more new files: the
  Suzaku Castle or Medieval Town ports over the Training Room, NULSPACE, Aokigahara). A **variation** only tweaks
  its stage (lighting, colours, a few textures). The guess and its reason are in `registry.json` (`kind`,
  `kind_reason`).
- A tile gets a cell of its own after the game's stages, with its picture and name.
- A stage mod's **music option** (an option holding only the stage's music files: Moonlit Wilderness' 11 songs, SOTN
  Bloodlines' 12, SiRN Training Room's 7 BGM choices) is no look and no variation since stageslots-10: its song is a track
  of the game's music list (see Added music), the tile keeps only its visual looks. The main option's own music stays with
  its stage. A look of such an option chosen before moves to its mod's tile (`registry.json` `moved`, followed by the plugin
  at its start).
- A variation belongs to its stage's cell. **X** (pad) or **R** (keyboard; the game's own key for it) previews the
  next one on the focused cell; the guide bar shows "Stage Variation" only when that stage has some (this hint needs the
  Native Core 0.8.2 or newer). **Confirm** chooses the shown variation; leaving the cell without confirming puts
  the chosen one back.
- Random Stage Settings: each cell has its own tick. Battle Settings' Random draws among every ticked cell, tiles
  included, each as likely as any other (the game's own draw counted a stage and its tiles as one). Only the drawn
  cell's original stage id goes to matchmaking. When the match is on it, your PC loads the drawn cell. When the
  opponent's stage is used instead, one of that stage's ticked cells is loaded.
- The VS screen shows the stage that is really loaded.
- Online is safe: only the original stage ids travel (the Training Room for a tile over it). The mod is visible on
  your PC only, so the other player sees the original stage.
- Each menu keeps its own choice: Battle Settings', Training's and Replays' are separate (Battle Settings' is used for
  online battles, Training's when Training loads its stage, Replays' for replays, the stage select screen's UP / DOWN
  for the battles it starts). Replay files only ever hold the vanilla stage id. Each battle's own load applies the
  choice of its menu: Training's tile stays after leaving Training, and after an online match found from Training.
- Pictures: the mod's own stage-select picture and thumbnail when it ships them, else cut from its screenshot,
  else the stage's own picture with the mod's name.
- `reframework\stage_mods\stage_slots.ini` overrides the guess and the names, one section per mod (the mod's key, its
  name, its source, or its archive / folder name, with or without its extension; a later matching section wins):
  `kind=tile` or `kind=variation`, `name=the name shown in the menus`. Lines starting with `;` or `#` are comments;
  any other value for `kind` is ignored and logged. The file is written as a commented template the first time; changes
  apply at the next start without rebuilding anything. Example:

  ```ini
  [SIRN Training Room]
  kind=variation

  [Suzaku Castle Over Training Room]
  name=Suzaku Castle
  ```

## Title screen packs

Title screen mods (Fluffy-style packs: a `modinfo.ini` and a `natives` tree with the title screen's movies, often
with files that skip the boot logos and the health warning) go **as downloaded** in `reframework/title_mods/`: the
`.zip`, `.7z` or `.rar` file itself, a folder, or a `.pak` (alone, or inside the archive or folder, as Fluffy installs it).
Archives are unpacked once into `title_mods\.cache`. A pak keeps only the hashes of its paths: its files are named from the
paths title packs have (`title_slots::known_paths()`) and from the packs shipped as files; a file named by neither
is a startup file (the log counts them). Each pack gets a key (`t` + 12 hex digits) from its archive or folder name, so a choice survives a new
download of the same file; names and authors come from `modinfo.ini`.

- Three settings, in `reframework/data/SF6_CostumeSlots_data/settings.json`: `"title_pack"` (`""` or missing: the
  game's own title; a pack's key; `"random"`: a draw among the backgrounds in `"title_random_pool"`), `"skip_intro"`
  (`true` / `false`, missing: `false`) and `"title_random_pool"` (the backgrounds Random draws from; at least one
  stays ticked). A key that names no pack gives the game's own title (logged). They are set in Options > Interface >
  Title Screen Selection (needs Native Core 0.9.9) and Interface > Other Settings (`skip_intro`).
- The chosen pack's title files are written into the stage pak at their real paths: its movies
  (`natives/stm/streaming/product/gui/gm/ui10000/part/title_*`) and its title sound banks
  (`natives/stm/product/sound/wwise/*title*.sbnk*`: `ui_title_m` the music, `narration_title_m` the narrator, as in
  "Alpha 3 Alternative Intro"; `re_logo.sbnk` belongs to the boot logo and stays a startup file). With `skip_intro`, the pack's other files are written too (boot logos, health
  warning); with the game's own title, or a pack that has none, those of the first pack that has some.
- The movies of every pack are in the stage pak, which is rebuilt at the first launch of a release with new title
  files, and when the packs change. The choice applies at the **next return to the title screen**, no relaunch.
  A pack that lacks one of the three movies (`title_start`, `title_loop`, `title_end`; "Alpha 3 Startup" has only the
  start) shows the game's own copy of what it lacks, as when it is the launch's pack; a pack without sound banks plays
  the game's own music and narrator (their copies are read from `re_chunk_000.pak` once some pack has banks).
  A pack's banks are checked against the game's sounds (the event banks `ui_title_es`, `narration_title_es`). Media in
  another codec are refused and the game's own music and narrator play: "Alpha 3"'s PCM stayed silent in game even with the
  sounds and the channel field adapted (`kAdaptTitleCodec`, off, 20/11). Media in the game's codec of another size are
  refused too (`kAdaptTitleSizes`, off): Alpha 3 re-encoded to the game's own Wwise Vorbis, the sounds' in-memory sizes
  patched in copies of the event banks, stayed silent as well (21/11). A media that is a **plain audio file** (a WAV, an Ogg
  Vorbis, an MP3 or a FLAC put in the bank, as the first "Alpha 3 Startup"'s 7.1 WAV) is converted instead of refused
  (`title_audio.cpp`, titleslots-17): decoded and written by the added music's code (`music_wem.cpp`), mixed down to stereo
  past two channels, a Wwise IMA ADPCM media (settings.json `"title_sound_codec": "pcm"` for Wwise PCM) under the same ids,
  the bank rebuilt and the game's event banks given the sounds' new codec and size in this pack's copies. The two Wwise
  layouts are the ones the game played in the added-tracks test of 28/11 (streamed, Music Player); in a title bank (in
  memory) played in game on 01/12 (the WAV test pack). When a pack's **music bank cannot be used** as it is (a Wwise media of
  another size or codec, as our Vorbis re-encode of "Alpha 3 Startup") and one of its title movies carries **PCM audio** in
  its container (QuickTime lpcm, sowt, twos, in24, in32, fl32, fl64, raw; ISO ipcm, fpcm; `title_start` first, then loop,
  end), that track becomes the music: the music bank's longest media that cannot be used, same id. Every other media of its
  refused banks that cannot be used (the narrator's too) becomes silence of its own length; all are written as the plain
  audio is, the event banks patched the same way (titleslots-18), all of them or none. A movie whose track is in another
  codec is logged and the game's own sounds play. The log says which. `stagetest --check-title-banks <game dir> <bank>...` runs the check offline,
  `stagetest --convert-title-banks <game dir> <out dir> [--pcm] <bank>...` the conversion. Such a pack is left out of Random's
  draws while you stay on the title screen (that playlist needs the three movies of one pack); it can still be drawn at a
  launch or a return to the title.
- Random is drawn **without repeats**: a shuffled list, every background shows once before any comes again, never
  the same twice in a row. The list is kept across launches in `reframework/data/SF6_TitleSlots_Data/shuffle.json`.
  A new draw is made at the launch, at each return to the title screen, and while you stay on the title screen (each
  loop cycle: the start, the loop and the transition after a key always come from the same pack).
- The pictures of the title page and editor (preview, thumb and band textures, and the check box textures) are in the
  stage pak too. A pack's picture is its modinfo screenshot.
- `reframework/data/SF6_TitleSlots_Data/registry.json` lists the packs (key, name, author, source, by name) and what
  this launch applied, for the plugin. Without a `title_mods` folder nothing is done.

## UI packs

Interface mods made for Fluffy Mod Manager (menu art, portraits, loading screens: a `modinfo.ini` and a `natives` tree
per option) go **as downloaded** in `reframework/ui_mods/`: the `.zip`, `.7z` or `.rar` file itself, or a folder.
Archives are unpacked once into `ui_mods\.cache` (a `.pak` is not read, the log says so). Every option of every mod can
then be ticked in the game, without Fluffy.

- The options form the tree Fluffy shows. Every folder with a `modinfo.ini` or a `natives` tree is a node.
  `DummyMod=True` is a title (no box). `AddonFor=<name>` hangs a node under the node of that name, also across
  archives: an add-on downloaded on its own joins its mod. A node with no `AddonFor`, or one that names no node, is a
  root. A root and everything under it is a **pack**: one row in the game.
- Under one parent, the options that replace a file in common are a **one-of group** (pick one, or none). The others
  are check boxes. Separate mods that are alternatives of each other (the 9 Loading Animations archives) are gathered
  into one pack, where they are a one-of group. That pack is named from the words their names share ("Loading").
  Alternatives replace nearly the same files: at least half of the files the two replace together are shared by
  both. Mods that only share some files stay separate packs (Round Announcement UI ships one loading screen among
  many files; Comic Art and Battlehud Portraits both have battle HUD portraits).
- Order: packs by name. Under each parent, the options by `MenuPriority` (highest first), then by name; then the sub
  groups by name.
- Several ticked options replace the same file: when they are in two packs, the later pack by name wins it (the log
  names each pair of packs that share files, and how many). In one pack, the option deepest in the tree wins it, then
  the later in that order. A preset (FG Artwork's *Default Set*, whose banners other options also have) is a box like
  the others. A deeper option ticked with it wins its own banner.
- Keys: a pack is `u` + 12 hex digits, a node `n` + 12 hex digits, both from the archive or folder name and the
  node's folder inside it. A choice survives a new download of the same file under the same name.
- Choices: `"ui_choices"` in `reframework/data/SF6_CostumeSlots_data/settings.json`,
  `{ "<pack key>": ["<ticked node id>", ...] }`. A pack that is missing has nothing ticked: the game's own files. Ids that
  name no option are ignored (logged).
- In the stage pak:
  - every option's files, at private paths (`natives/stm/_uislots/<pack>/<node>/...`). Identical data is stored once.
  - the ticked options' files at their **real paths** too. The game loads some interface files once, at boot, and keeps
    them (the character select's portraits): written there, they show the choice from the launch on.
  - the game's own copy of each real path written that way (`_uislots/game/...`, from `re_chunk_000.pak` and its sub
    paks).
  - each node's picture, `_uislots/<pack>/<node>/preview.tex` (its modinfo screenshot at 1920x1080 BC1, 1 MB), and the
    pack's, `_uislots/<pack>/preview.tex`. Past 256 MB of pictures, the others are left out.
- Pictures (UI packs, title packs) are converted once: the result is kept in `ui_mods\.cache\_pictures` (title packs:
  `title_mods\.cache\_pictures`), named from the screenshot's path, size and last write time. A changed screenshot is
  converted again; files no pass asked for are removed after a build. The log gives the time of each part of a rebuild.
- **A choice changed in the game is served at once** (`SF6UISlots_Apply`). The redirection serves each file whose
  option changed from its private copy. It serves the game's own copy when nothing ticked replaces it any more. The new
  choice shows at the next load of the file (the Fighting Ground banners: the next time the menu opens). A file the
  game keeps in memory stays as it is until the plugin swaps it on screen (`SF6UISlots_Overrides` lists those
  textures), or until the next launch. The choices are written at the real paths, so **a choice changed since the last
  launch rebuilds the stage pak** at the next start (the log says so).
- **Per fighter.** A file under `character_image/<digits>/` belongs to that fighter (the folder decides, not the file
  name). A choice id may be `"<node id>@<fid>"` (e.g. `n13a08299e134@013`): that option for the fighter only. It is kept
  when the node is an option with files under that folder; it is dropped for an unknown fid, for a title, and when the
  whole id of the node is ticked too. The stage pak also holds the game's own copy of every fighter texture of any
  option (`_uislots/game/...`), ticked or not.
- `reframework/data/SF6_UISlots_Data/registry.json` lists the packs and their nodes (depth first, in display order:
  id, parent, name, description, title or option, one-of or box, group, files, picture, depth, source) and the options
  this launch ticked (`"applied"`). A node with files under fighter folders also has `"fighters": { "013": ["<real
  texture resource>", ...] }` (a fid with no texture: `[]`) and `"fighters_only"` (all its files are under fighters).
  The top level has `"game_textures": { "<real resource>": "<resource of the game's own copy>" }` for those textures.
  Without a `ui_mods` folder nothing is done: the stage pak is not rebuilt, and the
  registry goes.

## Added music

`reframework\music_mods` (made with its README at the first start): every track there is ADDED to the game's Music
Player, Character BGM settings and battle BGM; nothing of the game's music is replaced (`stages/loader/music_slots.cpp`).

- `Song.mp3` (`.mp3 .ogg .wav .flac`): a track of the series **Wael3rd** (the default logo, `packaging/art/music_default_logo.png`,
  embedded by `tools/music/make_default_logo.py`).
- `My Series\*.mp3`: a series named after the folder, tracks in file name order (numbers as numbers: 2 before 10); its logo is `cover.png` / `cover.jpg`, else
  the folder's first picture, else the default. Every logo is cut to its centre square, resized to 512 and 256 and masked to
  a disc (anti-aliased edge, transparent corners: the game's logos are such discs), written BC3.
- A replacement-style music mod (an archive or folder with the game's sound files, `snd_container\cnt_bgm\...`, as Fluffy
  installs them): its banks are renumbered and added as a new track named from its `modinfo.ini`; its own containers (the
  redirect of the game's track) are not used, the game's track stays.
- A stage mod's music option (`reframework\stage_mods`, handed over by the stage loader: `music_slots.hpp` `StageSong`):
  a track named after the option, in a series named after the stage mod (its logo cut from the mod's screenshot), ordered
  by the option's folder name, key `stage:<mod>/<option folder>`. Its song is carried as it is: the one Wwise Vorbis media
  its bank streams (every media id of the bank must hold the same bytes), not decoded, not levelled. Not offered anywhere,
  with a log line saying why: an option with no music of its own (SiRN's: its containers point the stage at a game music),
  a music in pieces (a dynamic music, media of different contents), a media other than Wwise Vorbis. The same option
  seen twice (the mod installed twice) or the same song in two options: added once.
- A track's title (`common/music_title.hpp`, shared with the Mod Sorter): the file's title tag (ID3v2 / ID3v1, OGG and FLAC
  Vorbis comments, WAV LIST/INFO INAM) when not blank, else the file name without its extension and its ordering prefix
  (leading digits then `.`, `-`, `_` or `)`, spaces around allowed: `07 - Song`, `123.Song`; not `99 Luftballons`, not
  `1.5 Remix` / `2-4-6-8 Motorway`, not a name that is only a number). The catalogue's SortId follows the file names.
- Numbers (`stages/loader/music_numbers.hpp`): the registry keeps each track's path and its audio digest
  (`music_title::audio_digest`: the audio bytes, tags left out). A track takes, in order: the entry of its path; else the
  entry of a file gone this start with the same audio (same folder first, then the lowest number); else (an entry of
  1.52.2, no digest) the same file name but its ordering prefix. A renamed folder keeps its series (the series most of its
  tracks come from, when that folder is gone and they outnumber its own). Every game track's number encodes its series
  (7 SSS NNN, 505 of 505), so a file moved to another folder gets a number of that series and its old number becomes an
  alias (its container keys point at the new track's prefabs). A 1.52.2 registry whose renamed folder got new numbers is
  healed once: the older entry takes the path back, the newer number becomes its alias. The cache is keyed on the digest
  (1.52.2's whole-file names are taken over by a rename, not converted again).

Per track and use (battle, Music Player, preview): the prefab, container, event list and package of the game's track
70009018 renamed; its bank derived from that track's bank (the intro segment once, the main segment looped, the battle bank's
MusicSwitch state tree kept; the main segment's short extra layer taken out), playing one media: the audio decoded (dr_mp3,
stb_vorbis, dr_wav, dr_flac), stereo, 48 kHz, Wwise IMA ADPCM (the format the game played in the tests of 28/11), streamed
from its package with a 0.5 s prefetch in the bank (a stage mod's song: its Vorbis media as it is, the bank's plugin Vorbis,
the prefetch its head up to the first packet boundary 0.5 s in). Then one row each in `bgmuidatauserdata` (SortId 1000000 +: after every
game row, StreamNG off), `bgmtitlemessage.msg` and the prefab containers of `flow/version_update/ver_02_0110/snd_cmn.scn`
(BGM_JUKEBOX, BGM_JUKEBOXPREVIEW, BGM_BATTLEJUKEBOX: the Music Player finds a track's prefab there by its number's text);
per series a row of `bgmseriesmessageuserdata`, its name in `bgmseriesmessage.msg`, a logo pair and a row of
`bgmlogotexturecatalogdata_ver1230`. Every game table is parsed and must rebuild byte-identical first, else no music is added
(a game update: logged). All of it is built from the game's own files read from `re_chunk_000.pak`; nothing of them is shipped.

Numbers stay from one start to the next (`reframework\data\SF6_MusicSlots_Data\registry.json`): series 900 (Wael3rd) and
901 to 999 (folders), tracks `70000000 + series x 1000 + n`. The new Wwise ids are checked against those of the game's BGM banks
(cached in `game_ids.bin`). A file removed keeps its number, which then plays the game's main theme (70012001) and has no row
in the lists, so a saved Character BGM stays valid. The converted audio is cached by content in `cache\`: an unchanged library
is not converted again. The stage pak is rebuilt when `music_mods` changes; without any track, nothing changes for anyone.

Online: the music is local. The plugin's `music_guard.cpp` replaces our numbers by the game's main theme in the Music Player and
Character BGM settings the game sends to Capcom's server (`HatoClientAPI.Api.Outlog`); OFF until checked in game.
`stagetest --music <game dir> <work dir> [music mod...]` builds three times on a scratch folder (conversion, cache, a file
removed) and checks every structure read back. `stagetest --music-base <game dir> <out.pak>` writes a stand-in
`re_chunk_000.pak` (the game files the music reads, 33 MB) for a scratch game folder with stage mods; after `stagetest <that
folder>`, `stagetest --music-check <game dir> <that folder> <its stage pak>` checks the same structures and each stage mod's
song (carried byte for byte, Vorbis in its 3 banks, prefetch on a packet boundary).

## Limits

- **The choice is local, and it applies to every load of that stage**: training, arcade, replays, and online
  too (a random stage in ranked included), since the redirection is native and does not look at the mode. The
  game only knows the vanilla stage id, so another player sees their own version of the stage. To get the
  original back, select it again on the stage select screen. **Online play has not been tested.**
- Only the stage select screen of Fighting Ground > Versus was tested. The other places where a stage is
  chosen (rooms, Battle Hub, matchmaking settings) were not checked and probably show no UP / DOWN hint.
- A mod that replaces the stage itself (a patch pak, loose files) no longer shows in the tiles made on it: a tile gets the game's own copy
  (`_stageslots/_game/<hash>`) of each replaced file it does not bring. Not for cameras, nor for a stage whose sound alone is replaced.
- Files of a mod outside the stage's own folder (shared props: the bridge and World Tour area of Aokigahara,
  the lamps of the lighting pack) are replaced wherever the game loads them while the variant is selected. World
  Tour gets every stage plain since 30/12: it loads stage 0's files under its city, and Aokigahara's (World Tour's
  own area) bring a second camera, sound scenes and effect providers. A precaution; no harm was seen.
- The UP / DOWN hints were tested with a keyboard only.
- The preview is a 4:1 band cut from the mod's screenshot, more zoomed in than the game's own pictures.
- A mod's files under `natives/stm/product/gui/` (the game's menu pictures, such as the stage select images) are
  not served: a stage mod that ships one would replace that picture for every stage. The loader makes its own
  preview and thumbnail instead.
- **Stage mods installed through Fluffy Mod Manager are not variants yet**: their pak replaces the stage for
  everyone, the loader does not restore the original under it.
- A mod that hangs the game on its own hangs it here too (seen: *Aokigahara - no NPC* stays on the VS screen,
  also when installed as a plain Fluffy pak). Its Training Room level scene
  (`natives/stm/product/level/scene/ess/ess0000_00/ess0000_00_level.scn.20`) places four World Tour gimmicks
  (`om_setter`), which wait for World Tour systems a battle does not have. Its nine other files are the same as
  *Aokigahara with NPCs*, which loads: the mod's files without that scene, as a folder with a `natives` tree in
  `stage_mods`, load too. One cause is repaired: a texture whose level table declares
  wrong row sizes, which the game waits for forever (the Training Room pictures of Stage Lighting Overhaul,
  1.9.1). The log names each texture repaired or left out.

## How it works

The game imports `amd_ags_x64.dll` from its own folder, before any engine code runs. Its `DllMain`
(`proxy/slots_proxy.cpp`) runs the stage slots around the costume loader:

1. **Stage pass** (`stages/loader/stage_loader.cpp`, DllMain). Reads `reframework/stage_mods`, unpacks archives once
   into `stage_mods/.cache`, and recognises the stage of every file with `stage_paths.txt` (every game path
   holding a stage code `essNNNN_NN`, hashed at startup). Each file of a variant is stored in our patch pak
   under `pak_path_hash("natives/stm/_stageslots/<variant>/<vanilla hash>")`, next to its preview and thumbnail
   textures.
   The stage pak goes right above the mod paks and below the costume pak (marker
   `natives/stm/sf6_stage_slots.marker`). Every texture of a mod is checked first: a wrong level table is
   repaired (`texture_mip_check`, shared with the costume loader), a texture that cannot be repaired is left
   out. Nothing changed since last launch: the saved table is reused (a few ms).
2. **Costume pass** (`costumes/`). It recognises the stage pak by its marker and leaves it out of its scan
   and of its fingerprint, so adding or removing a stage mod does not rebuild the costume pak; its own pak
   stays above the stage pak (moved, not rebuilt, when the stage pak comes or goes).
3. **Redirection** (`stages/loader/stage_redirect.cpp`). The engine turns every file path into a pak hash through one
   function, `path_to_hash`. A small block of memory is reserved near the executable at startup; once a
   variant is selected, or a title screen or UI pack choice differs from what the launch wrote (and never in the
   first 20 s, unless a stage is about to load), the entry of `path_to_hash` gets a 5-byte jump to our
   detour, which swaps the hash of each vanilla file the selected variant replaces for its copy's hash. A
   tool that hooked the function first (HARD READ) stays in the chain. The selection is re-read from
   `state.json` when it changes.
4. **Native plugin** (`plugin/src/stages.cpp`, in `SF6_CostumeSlotsNative.dll`). Hooks on the stage select
   screen (shown, hidden, focus and preview changed), on UP / DOWN of its UI agent and on the VS screen: the
   variant's name between UP / DOWN hints and its preview, the thumbnail of each stage of the list (the
   `tex` texture of each cell's `e_mat_thumb` material, through the core's `ui_set_material_texture`),
   `state.json` written for the loader. Game thread only, texts written only when they differ, nothing done
   between events.

Outputs, in `reframework/data/SF6_StageSlots_Data`: `registry.json` (variants per stage, for the script),
`loader/variants.tsv` (the same with every redirection), `state.json` (selection); title packs:
`reframework/data/SF6_TitleSlots_Data/registry.json`; UI packs: `reframework/data/SF6_UISlots_Data/registry.json`. Log:
`SF6_StageSlots.log` in the game folder.

## Building

`build.bat` at the root of the repository (Visual Studio 2022 or Build Tools with the C++ workload) builds
both loaders and the tools into `build/`:

```
build\amd_ags_x64.dll   costume slots + stage slots
build\stagepak.exe, stagetest.exe, textest.exe
```

- `stagetest <folder>` runs the stage pass on a folder laid out like the game's (no game needed), and prints the
  variants and the UI packs' tree. `stagetest --selftest` runs the unit tests. `stagetest --make-base <out.pak> <path>...`
  makes a stand-in for `re_chunk_000.pak`, for the copies of the game's own files.
- `textest <image> <out.tex>` makes a preview, `textest --thumb <image> <out.tex>` a thumbnail;
  `textest --dump <in.tex> <out.png>` decodes either.
- `stages/tools/make_stage_index.py` rebuilds `stages/data/loader/stage_paths.txt` from REasy-parser's
  `SF6_STM.list` (point `REASY_PARSER` at your checkout).

Development notes (engine facts, test status, open items): [docs/DEV_NOTES.md](docs/DEV_NOTES.md).

## Third party

`stages/loader/third_party`: stb_image, stb_image_write, stb_dxt (public domain or MIT). bcdec (MIT: a mod's own menu
pictures, and `textest`) and the pak, archive and decompression code come from `common/`. See
[THIRD_PARTY.md](../THIRD_PARTY.md).
