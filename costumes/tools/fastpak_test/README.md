# fastpak_test: the costume pak, byte for byte

Offline checks of the costume loader's pak builder (`costume_loader.exe`) on a copy of a game folder
(the "lab": `reframework\costume_mods`, `reframework\data\SF6_Costumes_Data`, a `dlc` folder or a
junction to the game's, no `re_chunk_000.pak`: it is passed with `--base-pak`).

## pak_manifest.py

The SHA-256 of a whole pak and, per entry (table order), its hash, offset, sizes, attributes and the
SHA-1 of its data.

```
python pak_manifest.py <pak> -o before.txt
python pak_manifest.py --compare before.txt <pak or manifest>
```

`--compare` prints whether the whole files are identical and whether the entries are (offsets left
out), and exits 0 only when both are, 2 when only the entries are. Since 28/11 the loader writes the big files
into the pak as they come (`PakWriter::spill_into_pak`): the layout of two builds can differ (the free memory decides
which files wait in memory; an entry taken from the previous pak lands after the others), the entries may not. Used to prove that a loader change leaves its pak unchanged:
build with the previous loader, keep the manifest, build with the new one from the same registry
state (blank the `"fingerprint"` of `registry.json` to force a build), compare.

## incremental_test.ps1

IncrementalPak (the next build takes the files that did not change from the pak in place, see
`pak_sources.tsv` in `loader_core.cpp`) against a full build. For each scenario: a full build makes
the previous pak; the scenario changes the mods; an incremental build and a full build start from the
same registry state; their paks must hold the same entries byte for byte (`--compare` exit 0 or 2), and the
files written beside them must be identical.

```
powershell -File incremental_test.ps1 -Exe build\costume_loader.exe -Lab <lab> -BasePak <game>\re_chunk_000.pak `
    -Work <empty folder> -TouchFile <an archive of costume_mods> -ByteFile <a loose mod file the slots use> `
    -RemoveFile <another archive> [-Scenarios none,touch,byte,remove,byte_on]
```

Scenarios: `none` (nothing changed: the whole pak comes from the previous one), `touch` (an archive's
date changes: extracted again, its files read again), `byte` (one byte of a loose mod file changes, with
its date), `remove` (an archive taken out: the slots after it move). Runtime options are always on in these builds.
Every change is undone and the lab's data folder put back at the end; the lab's
pak is the last one built. Needs about three times the pak's size free on the lab's disk; three builds
per scenario. Exit code 0 when every scenario is identical.

## in_place_test.ps1 (InPlacePak)

The costume pak changed where it is (`PakWriter::update_in_place`, `loader_core.cpp`): when mods change, the new files are
appended past the end of the pak and its table is written again inside the rows reserved at the first build; what no entry
uses any more is zeroed on the disk (the pak is sparse) at the very end of the build, once `pak_sources.tsv` and the registry no
longer name it. `<pak>.undo` (old size, dates, header + table) is written before anything changes; `pak_undo_apply` (called
by `classify_patch_pak`, so by the costume loader, SF6_SlotsClean and the stage loader) puts the pak back exactly as it was when
a run was cut short. Written anew instead: more than max(8 GB, live data) of logical unused bytes, a hard link to the pak,
the pak held by the game or another program, fewer than 256 free rows, more entries than rows. `InPlacePak=off` in
`costume_mods\settings.ini` writes the pak anew at every change. Test hooks: `SF6_PAK_TEST_STOP=append|table` (the process ends
after the appended data / in the middle of the table), `SF6_COSTUME_TEST_MAX_DEAD=<bytes>` (the limit above).

```
powershell -File in_place_test.ps1 -Template <lab with archives, under C:\t\> -BasePak <game>\re_chunk_000.pak `
    -Exe build\costume_loader.exe -SlotsClean build\SF6_SlotsClean.exe -Scenarios add     (one scenario per call:
    add | remove | share | hardlink | dead | cut; `-File` does not split a list)
```

Labs live under `C:\t\inplace\` only (every path is checked). `pak_region.py --common <old copy> <new pak>` proves that the
bytes both tables still use did not change; `pak_manifest.py --compare` (exit 0 or 2) that the entries and the SHA-1 of every blob
are a full build's. `cut`: SF6_SlotsClean --dry-run puts the pak back, its size, last-write time and whole bytes are the old ones.
The existing `incremental_test.ps1` runs in place now (its `--compare` already accepts exit 2: another layout).

## Hollow cache files (HollowCache)

After a build that wrote its pak and `pak_sources.tsv`, the loader empties (NTFS sparse, first 64 KiB kept, size and dates
unchanged) the big files of `costume_mods\.cache` whose lasting key the list holds and that the scan did not read; a later
build that needs one fills it again from its archive (`cache_guard`, `loader_core.cpp`). Offline proof, on a lab with archives
(zip, 7z, rar): (a) a forced build (blank `"fingerprint"`) after hollowing has 0 refills and the entries of a build with
`HollowCache=off` + `IncrementalPak=off`; (b) delete `pak_sources.tsv`: every archive is read again, files filled again, same
entries, every file keeps its size and dates; (c) an archive replaced by another one, (d) an archive removed: same entries as
the lab without hollowing. `incremental_test.ps1` runs with hollow files unchanged. `HollowCache=off` in
`costume_mods\settings.ini` stops hollowing new files.

### Archives installed by the Manager (overdrive_installed.json)

An archive the SF6 OVERDRIVE Manager recorded in `SF6_Costumes_Data\overdrive_installed.json` (path, size, date) is hollowed
itself once its cache folder's hollow files are all in the new pak (`hollow_archives.txt` lists it; hand-dropped archives never).
A hollow file of such an archive is read from the previous pak; the previous pak's files that no game path uses in a build
(variant turned off) are kept under a private hash; an archive whose hollow files the previous pak cannot give back is left
out of the build and listed in `overdrive_needs_reinstall.json` (the Manager's Installed page shows "reinstall it"). Lab
proof: (a) build, archive hollow, forced build = the reference pak; (b) every variant of a mod off (its files leave the game's
paths: kept entries, the extra entries are exactly those), back on: the reference pak; (c) `pak_sources.tsv` deleted: no build
since 13/12 (below); (d) a hand-dropped archive keeps its bytes.

### The pak is the only copy (13/12): never a build without the hollow archives' bytes

12/12, a player's PC: a build found no usable `pak_sources.tsv`, left two hollow Manager archives out and still replaced the pak:
their only copy was gone (and the log that held the cause, deleted by the rotation). Since then (`loader_core.cpp`):
- a hollow archive whose bytes are found nowhere (not in the pak by its list or its table, cache folder gone) is left out, every
  other mod is built, and it is listed in `overdrive_needs_reinstall.json` with `"gone": true` and its display name: the game says
  so at the main menu in its own OK box (`plugin/src/lost_mods.cpp`), the Manager shows a red line with Reinstall / Remove. Its
  bytes the list still maps (a read that failed) are carried into the new pak (`add_kept_entries`);
- one case still stops the build (`hollow_build_blocked`): no list maps a pak of ours in place at all (`pak_sources.tsv` missing or
  of another format): the bytes may still be in that pak, so pak, list and registry stay the same bytes (the archives listed all the same);
- a list whose header names no pak in place (the pak's date changed, an earlier state of a pak updated in place) is checked entry by
  entry against the pak's own table (offset, sizes, attributes, content signature read from the pak) before giving up;
- the new pak's list is saved before that pak goes live (the rename, or the deletion of `<pak>.undo` for an update in place); the
  list it replaces stays as `pak_sources.prev.tsv` until the registry is saved, and a start takes it back when it is the one naming
  the pak in place (`settle_pak_sources`); a list that cannot be saved stops the build and changes nothing; the new pak goes in
  before the old ones go out;
- the log over 1 MB is kept as `SF6_CostumeLoader.log.1`.
`hollow_test.ps1` scenarios listlost, listheader, pakdate, listsave(_anew), killlist(_anew), killlive, killtable, normal, gonelist,
cachegone, nopak (test hook `SF6_COSTUME_TEST_STOP=list|live`); the box's text: `plugin/tests/lost_mods_test.cpp`.

An older loader's file (v1.69.0 to v1.73.3: `{archive, mod, why}`, no `"gone"`, no display name) is written again in this format at an
"Up to date" start (`reinstall_list_up_to_date`, 13/12: a player updated with nothing else changed was never told): each archive it
lists and every hollow archive get a build's verdict against the pak in place (cache folder gone, or hollow files its list does not
hold = gone); nothing gone = the file is deleted; the pak, its list and the registry are not touched (scenario `oldlist`). The game's
box and the Manager also read such a file as it is: an entry without `"gone"` is gone unless its reason is a read that failed.

### "Keep my mods already in the folders" (07/12): the "Up to date" start empties what the Manager recorded since

The Manager's Options button (`--keep-existing` on its command line) records the archives already in `costume_mods[_nsfw]` in
`overdrive_installed.json`. Nothing changes in the mods, so the loader finds its fingerprint and says "Up to date" without a build:
`hollow_managed_up_to_date` (`loader_core.cpp`) then empties the recorded archives whose size and date match, with the same function
and checks as after a build (`hollow_managed_archives`: cache folder complete, every hollow file of it in `pak_sources.tsv`). Nothing recorded and whole = nothing read (one stat per record).
`keepall_test.ps1` (labs under `C:/t/keepall/` only) proves it: after two builds the Manager records, the next start logs
"Up to date" and the archives are sparse with the same size and dates, the pak and `registry.json` are the same bytes, a third start
does nothing, a forced build from the emptied archives has the entries of the first pak.

### Review fixes (06/12): what the loader now does, and the lab proofs

`hollow_test.ps1` runs them all (labs under `C:\t\hollow\` only, the game folder never in a variable; see its header):
- `fingerprint` / `moved` (C1): the previous pak is found by its size and date written in `pak_sources.tsv`'s header, not by its name
  nor the game's fingerprint: a game update, a DLC, Fluffy, a pak at another number leave the hollow Manager archives built, entries
  = the reference. A kept entry is copied from the previous pak even when the writer has none (`IncrementalPak=off`, fingerprint changed).
- `oldloader` (C3): a folder with emptied files carries `.hcomplete` instead of `.complete`: a loader that knows nothing of hollow files
  (v1.68.0 and older, Zain's) finds no finished folder and unpacks the archive again. A zeroed zip / rar / 7z is refused by every
  extractor ("unreadable zip", "corrupted rar data"): no crash, no zero in its pak; the mods that came only from a hollow archive are
  missing from its pak (the old loader cannot know them).
- `reinstall` (H1, L2): an archive counts as hollow only when its last bytes are zeros (a zip / 7z / rar never ends so): the same
  file put back is whole again, its line is dropped.
- `incoff` (H3, M3): `IncrementalPak=off`, every variant of a hollow archive's mod off then on: the files are kept in the pak then used again.
- `undo` (H4): a hollow archive out of the scan (Manager's Undo window, renamed): its cache folder is not purged, its pak entries are kept.
- `locked` (H2): everything is read again while an archive cannot be read: no empty entry, the mod is left out, the build starts again
  without it (twice at most), the rest builds.
- `skip` (M1): `SF6_COSTUME_TEST_SKIP_UNLOCKED=1` plays the 10-minute lock wait that timed out: with emptied files in the caches no build.
- `slotsclean` (C2): SF6_SlotsClean lists the hollow archives and stops unless YES is typed (`--delete-hollow-archives`); dry runs list them.

## build_cache_test.ps1 (the build cache)

The costly checks of a build (a mod's outfit against the game's, versions and identical meshes, add-ons' fit, the slot
check, the colour swatches...) are kept in `build_cache.bin` beside the registry with everything they read, and taken
back while none of it changed (`bcache` in `loader_core.cpp`). Each scenario changes the lab's mods, builds with the
cache, then builds from the same state with a reference loader and no previous pak (a full build); every pak entry and
every file written beside it must be the same. `BuildCache=off` in `settings.ini` (or `SF6_COSTUME_TEST_NO_BUILD_CACHE=1`)
builds without it; `SF6_COSTUME_TEST_BUILD_CACHE_LOG=1` names each kept check made again and what it read that changed.
`SF6_COSTUME_TEST_DLC_DIR` reads the game's DLC paks from its own folder (nothing linked into the lab).

```
powershell -File build_cache_test.ps1 -Name <scenario> -Lab <lab> -BasePak <game>\re_chunk_000.pak -DlcDir <game>\dlc `
    -New build\costume_loader.exe -Old <reference costume_loader.exe> -PakTool build\paktool.exe
```

Scenarios run on 13/12 (82 archives, 62 outfits): an archive added with a cache made by another build of the loader, two
removed, two added, one removed, one added, a variant turned off (`variant_choices.json`), an archive made a folder mod,
a texture of that folder changed in place (same size), an archive rewritten under its own name: all the same.
