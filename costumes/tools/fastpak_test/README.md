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
paths: kept entries, the extra entries are exactly those), back on: the reference pak; (c) `pak_sources.tsv` deleted: the
hollowed mods left out and listed, the pak equal to a lab without them; (d) a hand-dropped archive keeps its bytes.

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
