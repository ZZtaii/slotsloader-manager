# The Slots Loader in this repository

Since 14 Nov 2026 the Slots Loader here is the one of the SF6 Mod Suite line, copied from
[Wael3rd/SF6-ModSuite](https://github.com/Wael3rd/SF6-ModSuite). It replaces the Slotsloader fork (last release
`loader-v1.10.9`, still in this repository's history at that tag).

Since 21 Nov 2026 Wael3rd/SF6-ModSuite holds only the releases; the suite's code is in Wael's private repository
`Wael3rd/SF6_ModSuite_Private`, with the same release tags. The sync takes the release (zips, version, notes) from
the public repository and the source from the same tag in the private one.

## Copied from

Synced to: `2f6b00a2bbfa999b495b870645f33208a191e8aa` (release `v1.78.7`).

**The Manager's loader (31 Dec 2026).** `dependencies.json` offers Managers the carried pre-release `slotsloader-v1.47.1.6-fixes`
(Slots Loader 1.47.1.6) and Native Core 0.9.92 of v1.78.5.

1.47.1.6 is Wael's 1.47.1 zip of v1.78.7, slimmed,
with its own `amd_ags_x64.dll`, `SF6_CostumeSlotsNative.dll` and `modinfo.ini` saying 1.47.1.6. The Manager 1.8 zip carries 1.47.1.5, which differs in `amd_ags_x64.dll` only. The DLLs are
built from the source here, which is v1.78.7 plus these changes that are **not in the suite** (how they work: docs/MANAGER_CONTRACT.md):

- Borrowed physics, `costumes/loader/loader_core.cpp` (`borrow_parts`, `LOADER_PAK_ID`), carried since 1.42.0.2. An outfit that
  takes its hair from another outfit (most Outfit 5s) also gets the mod's physics for it: the `.chain` or `.jcns` file and the
  user file that names it. Without it such hair hangs stiff as an extra outfit.
- Outfits linked to the Mod library (`SF6-LINKED-OUTFITS-1`): a big texture the Manager emptied is read from the loader's own pak.
- VFX on extra outfits (`SF6-OUTFIT-EFFECTS-1`, `outfit_vfx`, `stages/loader/vfx_mods.*`).
- Textures a mod names and does not bring are filled in (`SF6-FILLS-TEXTURES-1`); textures outside `product/`; each outfit its own copy
  of the mod's private textures; broken texture size tables repaired.
- New in 1.47.1.5 (30 Dec 2026): from the user's random-outfit-fixes ZIP, damaged mods left out alone and settings files
  written whole (`loader_core.cpp`, `patch.cpp`, `common/pak.*`); in the **plugin** Outfit 2 to 4 and Random with chances for "Outfit Others See"
  (`SF6-OTHERS-SEE-OUTFITS-2`), `"resend_profile"` (off without Random), Random lists read only after the login, locked type lookups (`plugin/src/`, `locale/`, `words_table.inc`, tests). The zip needs
  our own build of `SF6_CostumeSlotsNative.dll` too, no longer Wael's. The plugin does not build from this repository alone: it includes
  `traininglab/src/ranges_table.hpp` of the suite, which is not copied here.
- Extra stages (1.47.1.5): the hook goes in when the first stage loads instead of after 20 s (`stage_redirect.cpp` `g_stage_loads`), and the game's own
  files under a mod that replaces the stage (`stage_loader.cpp` `replaced_stage_files`), and every stage plain in World Tour (plugin `stages.cpp`
  `pre_world_tour`). All are of use to the suite.
- Save space on Linux (`SF6-LINKED-LINUX-1`, 1.47.1.5): under Wine and Proton a big texture is swapped for a small file with a mark
  and a hole, and a lock file is shared with the Manager. `common/hollow_file.hpp`, `common/pak.cpp` (`commit_update`), `loader_core.cpp` (`linked_*`,
  `LinuxLock`), `loader_core.hpp`, `proxy/slots_proxy.cpp`, test `common/tests/hollow_linux_test.cpp`. Not tried in SF6 on Linux yet.
- The face file a swap names in its texture pack's folder (`FacialBlend_UV.gpbf`, 1.47.1.5): `fill_missing_buffers` in `loader_core.cpp`,
  `mdf2_buffer_bindings` and `mdf2_rebind_buffers` in `patch.*`. Manager mode only. Of use to the suite.
- Parts a mod keeps in a folder of its own (`esf013/ino/02/`, 1.47.1.6): the files the mod's scene names there are the
  outfit's (`detect_mod_costumes`, `follow_mod_scene` in `loader_core.cpp`). Without it the outfit kept the game's hair and the log
  said "file not found, not followed". Of use to the suite.
- World Tour masters (`SF6-WORLD-TOUR-MASTER-2`, 1.47.1.5): `costumes/loader/master_prefab.hpp` and `master_rsz.hpp` (new) and `load_manager_masters`, `dress_masters` in
  `loader_core.cpp`. Manager mode only.
- File properties for `amd_ags_x64.dll`: `proxy/slots_proxy.rc` and its two lines in `build.bat`. They must never describe the
  file as AMD's library ("AMD GPU Services"): the Manager tells the game's own file apart by that text.

**The zip of the next sync has none of them**, and a sync pull request that changes `loader_core.cpp` or `build.bat` takes them out of
the source too (#115 did). Carry them again on that release, or merge it once the suite has them.

"Delete old Slots Loader pre-releases" runs whenever `dependencies.json` changes on main and keeps only what it names, the Latest
Manager's build and open sync pull requests. To go back to 1.47.0.1, publish `slotsloader-v1.47.0.1-fixes` again with the same
zip first, then take `dependencies.json` of commit e53ae9d.

The sync treats v1.78.7 as done (a carried build: the approved pre-release's tag has a name after the version). The next suite
release is synced as always, with `dependencies.json` moving to it in its pull request.

The paths in [.github/upstream-paths.txt](.github/upstream-paths.txt) are byte for byte that commit, except
`costumes/loader/loader_core.cpp`, `loader_core.hpp`, `patch.cpp`, `patch.hpp`, `common/pak.cpp`, `pak.hpp`, `hollow_file.hpp`, `proxy/slots_proxy.cpp`, `stages/loader/vfx_mods.cpp`, `vfx_mods.hpp`,
`docs/MANAGER_CONTRACT.md`, `build.bat` and the added `proxy/slots_proxy.rc` (above):

- the Slots Loader: `costumes/`, `plugin/`, `common/`, `proxy/`, `stages/`, `updater/`, `tools/`, `packaging/`,
  `build.bat`, `TESTING.md`, `THIRD_PARTY.md`;
- what the plugin's build needs from elsewhere in the suite: `core/include/` (the Native Core's API header),
  `colormod/include/` (the Color Mod's entries header) and `colormod/third_party/` (nlohmann/json);
- his docs: `docs/FLUFFY.md`, `docs/MANAGER_CONTRACT.md`, `docs/REFRAMEWORK_COMPATIBILITY.md`,
  `docs/RUNTIME_OPTIONS.md`, `docs/SLOTS_LOADER_1.13_CHANGES.md`.

It includes the Manager-mode work merged there from this side (pull requests #3, #4 and #5): af2ff15, 5ddf0a6,
10ff2e0, d14a8b4, 7a97ac6, bc54835, f0f1722.

## Not copied

- `core/src/`, `colormod/src/`: the Native Core and the Color Mod, which hold LL's REFramework helpers
  (`ll_common.hpp`), used and redistributed by Wael with LL's permission. They are installed from Wael's own zips.
- `report_mod/` (Report a bug): it is built with much of the Recording Manager's code (`crsm/src`: Steam ticket,
  community HTTP). It ships inside the official Slots Loader zip, and Manager mode keeps it off.
- `crsm/`, `profile_mod/`, `custom_combos/`: other modules of the suite, not part of the Slots Loader.
- His `README.md`, `CHANGELOG.md`, `COMPATIBILITY.md`, `LICENSE`, `.gitignore`: this repository keeps its own (the
  Manager's Assistant reads `README.md` and `COMPATIBILITY.md` here; `LICENSE` here is MIT, Wael and ZZtaii).

## What the Manager installs

[dependencies.json](dependencies.json) names the approved version of each zip, its release, file name, size and
SHA-256. The Manager reads that file from this repository's `main` branch and refuses a file unless size and SHA-256
match. A new version reaches users only once this file names it.

Since Manager 1.0.21 the Slots Loader comes as a slim copy of the official zip: the same files, byte for byte the same
content, without the ones the game doesn't need (listed in [.github/loader-slim-skip.txt](.github/loader-slim-skip.txt):
the cover picture, the game title screen's preview picture, Report a bug, `SF6_SlotsClean.exe`, the audit script). It is a pre-release
`slotsloader-v<version>` of this repository (never Latest), named in `slots_loader.slim`, beside the official entry.
Since 28 Dec 2026 it is made by hand: **Run workflow** with "Make the pre-release" ticked builds it from the official zip
(checked against its SHA-256), publishes it and opens the pull request that names it. An entry without `slim` gives
every Manager the official zip. Managers 1.0.21 and later download the slim
copy; older ones keep downloading the official zip of the same entry. A copy of the official zip in a mod library is
still used, and installing it leaves out the same files.

## Building

`build.bat loader`, `build.bat plugin`, `build.bat sorter` (his script, unchanged). The full `build.bat` without a
target, and `build.bat report`, also need sources that are not here (the Native Core, the Color Mod, the Recording
Manager).

## Syncing

The workflow [Sync with the SF6 Mod Suite](.github/workflows/sync-suite.yml) runs every 30 minutes and on demand
(Actions, **Run workflow**, optionally with a release tag such as `v1.37.0`; an older tag goes back to it). When the
suite has a new release it opens a pull request (and makes no pre-release, see above) that copies the paths above from that release's commit, checks each
path's tree hash, updates `dependencies.json` and the "Synced to" line above. Merging the pull request after testing
is the approval. Each pull request is a full copy of one release, so skipping releases is fine: a newer pull request
closes the older open ones. When a file name already approved shows another SHA-256 upstream (a zip re-uploaded under
the same name), the pull request is titled "Re-uploaded" and says to compare the files before merging; until then
Managers refuse the new file. An older release or package is only taken when asked for by tag on **Run workflow**.

The repository needs, once:

- Settings, Actions, General, Workflow permissions, "Allow GitHub Actions to create and approve pull requests";
- the repository secret `SUITE_SOURCE_TOKEN` (Settings, Secrets and variables, Actions): a token of an account with
  read access to `Wael3rd/SF6_ModSuite_Private`. The workflow's own token cannot read another owner's private
  repository, and fine-grained tokens only reach repositories of their own owner, so it is a classic token with the
  `repo` scope. It is used only to read that repository's code and tags; everything else uses the workflow's token.
  When it expires the sync fails at the source step and says so; put a new one in the same secret.

By hand, from the repository root: `SUITE_SOURCE_TOKEN=<token> python .github/scripts/sync_suite.py [--release vX.Y.Z]
[--allow-older]`, then review `git diff --cached` and commit.
