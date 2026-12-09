# SF6 OVERDRIVE EDITION updater

When a newer release of the suite is out, the game says so once per launch, at the main menu, in its own Yes / No message box, and
installs it on Yes: download, checks, swap of the files, then the game closes and Steam starts it again. No new DLL, no new EXE: the code
here is compiled into the **Native Core** (`sf6core_native.dll`) and the **Slots Loader's plugin** (`SF6_CostumeSlotsNative.dll`).

## Outside the game: SF6 OVERDRIVE MANAGER

`SF6_OVERDRIVE_Manager.exe` (`tools/sorter/suite_update.cpp`; the Mod Sorter, `SF6_ModSorter.exe`, before 2.0.0) drives the same
code with the game closed: the same manifest, checks, swap, `state.json` and `update.log` (its lines start with `overdrive manager:`,
`mod sorter:` before 2.0.0). Two differences. The installed versions are read from the DLLs'
files (`update_pe.cpp`: nothing is loaded or run). And nothing is installed while the game runs: the game's own box does that. A
look at the latest release writes nothing where no package of the suite is installed. Its zip is no package: the game never installs
it. `make_manifest.py` lists it apart, under `"tools"` (see The manifest), and the tool (Mod Sorter 1.1.0 and later, the Manager)
updates itself from that entry: its zip downloaded, size and sha256 checked, the exe extracted next to the running one, checked against Smart App Control, then
two renames (the running exe -> `.old`, the new one in its place under the running exe's name; a running exe can be renamed) and the
tool starts again; the `.old` copy is deleted at the next start. Its version is `tools/sorter/version.hpp` (`--version` prints it).

The Manager also installs what the game folder does not have yet (its Home page): the packages chosen, with the packages they need,
and REFramework from the manifest's `"base"` entry, only where the game folder has no `dinput8.dll` (a REFramework already there is
never touched). No updater reads `"base"`: the game never installs REFramework (see The manifest).

## Who runs it

Every package but the Slots Loader needs the Native Core; the Slots Loader's plugin works without it. So in any combination one of the
two is there, and no package needs a new one. Both export `sf6suite_updater_rank()` (`(kUpdaterVersion << 8) | role`, 0 before their
init); at its first frame each copy compares its rank with the other's and only the highest runs the updater: the newest updater code,
then the core. A DLL of a release before the updater has no export and never runs it.

## The version each package reports

Its main DLL's `sf6suite_package_version()` export: `kVersion` (Color Mod `colormod/src/common.cpp`, Recording Manager
`crsm/src/common.cpp`, Profile Mod `profile_mod/profile_mod.cpp`, Custom Combos `custom_combos/custom_combos.cpp`, a package since
1.37.0: an updater before it skips that id; Training Lab `traininglab/src/version.hpp`, a package since 1.52.0, updater 9),
`CORE_VERSION` (core), `kPackageVersion` (`plugin/src/version.hpp`,
the Slots Loader package's version, checked by `make_suite_packages.py` against `--version`). The host asks the DLL loaded in the game,
from the game folder, never its bytes. A Native Core without the export answers through `sf6core_get_api()->get_version`. A DLL that
reports nothing (built before the updater) is never offered an update: **the first release with the updater must rebuild every package's
DLL**, unchanged ones included, or those stay out of the updater until their next release.

"Newer" is a version compare (`1.26.1 > 1.26.0`, `0.9.10 > 0.9.9`, a `-suffix` before its release), never a hash: a developer's own
build (an equal or higher version) is never offered anything.

## Packages new to the player (updater 10)

A package whose main DLL is not in the game folder is left out (`make_plan`), unless its manifest entry says `"offer_new": true`
(`make_manifest.py` `OFFER_NEW`: Training Lab, since 1.52.0). Then it is offered in the same box as the updates, its line reading
`SF6 Training Lab 1.0.0 (new)`, and installed exactly as an update is: the same download, size and sha256 checks, staging, Smart App
Control, all-or-nothing swap (its files are "added"; an undone swap removes them), kept zip. It is not offered:

- when no package of the suite is installed (the Manager's look at a folder without the suite);
- in Manager mode (the Slotsloader Manager installed the Slots Loader): the updater never adds a package to the Manager's install,
  even with `"check_in_manager_mode": true` (updates there follow the rules of The Slotsloader Manager's installs, unchanged);
- once the player answered **Ignore** on a box that offered it: besides `ignored_suite_version`, its id goes to `declined_new` in
  `state.json`, and no later release offers it as new again (**No** asks again at the next start, as for any offer);
- once it was seen installed and is gone since (`seen_installed`, written by every check the first time a package is there): the
  player removed it, or Fluffy Mod Manager turned it off. A package removed before updater 10 first ran is not known as removed.

Players still get it from its own zip or the all-in-one too; once there, it is updated like any other package.

**Needs** (`"requires": { "native_core": "0.9.38" }`, from the zip's `modinfo.ini` "Requires SF6 Native Core X or newer", the line
`make_suite_packages.py` writes from its `*_MIN_CORE`): every planned package's needs are met by what is installed or planned;
otherwise the needed package is planned too, when the release has it at that version and the rules above allow it (an update, or a
fresh install outside Manager mode, even one the player declined on its own: it shows in the same box, `(new)`); otherwise the
package that needs it is left out, with the reason in `update.log` (`color_mod 0.27.0: needs native_core 0.9.40 or newer
(native_core: installed by the Slotsloader Manager...): not offered`). `make_manifest.py` stops on a need the release itself does
not meet.

**Which updater runs it.** The update TO a release is run by the updater the player already has. Updaters before 10 do not read
`offer_new` or `requires`: version 8 (1.51.x) does not even know the `training_lab` id and skips it, version 9 knows it and leaves
it out as not installed. So the update to 1.52.0 installs no new package; but the 1.52.0 core it installs carries updater 10, and
at the next start (the restart the success box offers) that updater reads the same latest manifest and offers Training Lab as new.
A player with no Native Core (the Slots Loader alone, whose 1.52.0 plugin is 1.51.2's, updater 8) is not offered it until a release
ships a plugin with updater 10; that updater then offers Training Lab and the Native Core it needs, both `(new)`.

## The manifest

`manifest.json`, an asset of each GitHub release, written by `packaging/make_manifest.py` (called by `make_bundle.py`), signed in
`manifest.json.sig` beside it (since updater 11, see Signing). The game reads
`https://github.com/Wael3rd/SF6-ModSuite/releases/latest/download/manifest.json` and the zips from
`https://github.com/Wael3rd/SF6-ModSuite/releases/download/<tag>/<asset>`: fixed addresses, HTTPS (WinHTTP, the system's certificate
checks), redirects followed by hand only to `github.com`, `release-assets.githubusercontent.com` and `objects.githubusercontent.com`. No
Authorization header, no cookie, nothing about the player is sent.

```json
{ "format": "sf6suite-manifest-1", "suite": "1.30.1", "tag": "v1.30.1",
  "packages": [ { "id": "color_mod", "name": "SF6 Color Mod", "version": "0.26.1", "asset": "SF6_ColorMod_0.26.1.zip",
                  "size": 1418590, "sha256": "13c2eba9...", "proof": "reframework/plugins/SF6_ColorModNative.dll" } ] }
```

Read as hostile input (`update_logic.cpp`): 64 KiB and 8 levels at most, every field of its type, a known id's `proof` must be the file
this code knows, an asset is a bare `.zip` name, a size 64 MiB at most; an unknown id is skipped (a later package), anything else refuses
the manifest.

A tool's zip (SF6 OVERDRIVE MANAGER, the Mod Sorter before it: same id) is listed apart, never among the packages:

```json
  "tools": [ { "id": "mod_sorter", "name": "SF6 Mod Sorter", "version": "2.0.0", "asset": "SF6_OVERDRIVE_Manager_2.0.0.zip",
               "size": 1412345, "sha256": "5f0c...", "file": "SF6_OVERDRIVE_Manager.exe" } ]
```

The game reads the key and installs nothing from it; an updater older than 1.34.0 does not know it and ignores it.

REFramework, for the Manager's fresh installs only, has a top-level key of its own (`make_manifest.py`, from the release's
`REFramework_SF6_<version>.zip`):

```json
  "base": [ { "id": "reframework", "name": "REFramework", "version": "1.5.9.1", "asset": "REFramework_SF6_v1.5.9.1.zip",
              "size": 5420568, "sha256": "0656...", "proof": "dinput8.dll" } ]
```

No updater reads it (they look up their keys by name): `updater/tests/update_test.cpp` checks that the manifest reads the same with
or without it, and the parsers of 1.32.0, 1.37.0, 1.44.0, 1.51.2, 1.58.0 and 1.59.1 were run on a manifest with it (same packages).

Two optional keys of a package (updater 10), each read on its own: `"offer_new": true` (anything but a boolean counts as false) and
`"requires": { "<id>": "<least version>" }` (at most 8; one that is not as expected leaves that package out of the plan, with a
note). Updaters before 10 look up the keys they know by name and ignore these; the manifest stays under its 64 KiB and 8 levels
(`requires` is level 4). Checked with the parsers of updaters 4 (1.37.0), 8 (1.51.2) and 9 on the 1.52.0 manifest: read, the Native
Core offered, `training_lab` skipped (4, 8) or left out as not installed (9).

## Signing (updater 11)

The manifest is signed: `manifest.json.sig`, an asset of the same release, is a detached **Ed25519** signature (RFC 8032, SHA-512:
Monocypher 4.0.3's optional `monocypher-ed25519`, `common/third_party/monocypher`, THIRD_PARTY.md) of the manifest's exact bytes, in
128 hex digits and a line end. Whoever can publish a release can no longer push code to the players: a manifest is read only when
it is signed by a private key that never leaves the owner's PC.

**Where it is checked** (fail closed, before anything of the manifest is read: no valid signature = no manifest: nothing offered, one
line in `update.log`, no new text for the player):

- `update_install.cpp` `fetch_manifest` (in game) fetches `manifest.json`, then `manifest.json.sig` of the release the latest address
  redirected to (`releases/download/<tag>/manifest.json.sig`, the tag read from the first redirect, `release_tag_of`; the latest
  address only when that redirect is not the expected one), under the same rules (fixed hosts, https, redirects, 256 bytes at most),
  and checks it (`update_sign.cpp` `verify_manifest`). `fetch_manifest_at` does the same for one tag (the Manager's look at a
  release the server announced). What they return is a `SignedManifest`, the only thing `run_check` reads.
- `update_install.cpp` `run_check` refuses a `SignedManifest` that was not verified, then a manifest whose suite is lower than
  `state.json`'s `highest_verified_suite` (an old signed manifest replayed); a higher one raises it (only where a package of the suite
  is installed). Its plan carries `verified`; `run_install` refuses a plan without it before fetching anything.
- `update_host.cpp` `check_worker` hands the manifest's text to the News tab (`HostInfo::notes`) only once `run_check` accepted it.
- SF6 OVERDRIVE MANAGER, `tools/sorter/suite_update.cpp` `suite_check`: the latest manifest, the announced tag's
  (`fetch_manifest_at`), and a manifest file of the tests (`--manifest <file>`, its signature in `<file>.sig`) all go through
  `verify_manifest`; a suite lower than the Manager's own `highest_verified_suite` (its `settings.ini`, `%APPDATA%\SF6_ModSorter`)
  is refused too, with or without a game folder. `suite_install` and `self_install` refuse a plan whose manifest was not verified.
  The released exe trusts the release keys only, so a manifest file is no way around the check: only a manifest the owner signed
  can be read from a file. The offline tests run `build\update_tests\SF6_OVERDRIVE_Manager_testkeys.exe`, the same objects linked
  with `update_sign.cpp` built with `SF6UP_TEST_KEYS` (it trusts the test keys only); `packaging/sign_manifest.py` stops a release
  whose programs hold a test key.

The zips: `run_install` checks each download's size and sha256 as before, then reads each zip once into memory, checks those bytes
again and unpacks those bytes (`verify_bytes`, `extract_zip_data`); the Manager's own update the same (`extract_one_data`). A zip
changed on disk after its check is refused, never unpacked.

**The keys** (`updater/src/manifest_keys.hpp`, one header for the updater, the Manager and `sf6sign.exe`): two public keys, `active`
and `standby`; a signature by either is accepted. Their private halves, made by `sf6sign.exe keygen`, readable by the owner's
Windows account only, never in the repository:

- `%USERPROFILE%\.sf6_admin\manifest_key_active.priv`: signs every release (`packaging/sign_manifest.py`, called by `make_bundle.py`);
- `%USERPROFILE%\.sf6_admin\manifest_key_standby.priv`: unused while the active one is safe.

**Back both `.priv` files up, apart from this PC** (64 hex digits each; the `.pub` files and the header can be made again from
them). Losing both means no update can ever be offered again to a player whose updater checks signatures: they would have to install
a new release by hand. One lost or stolen: sign the next release with the other (`SF6_MANIFEST_KEY=<its .priv>`), and ship in it
clients whose `manifest_keys.hpp` holds that key and a new standby (`sf6sign.exe keygen`); a stolen key stays trusted by every
client that has it until the players update.

**Tests' keys**: `updater/tests/keys/` (`test_active`, `test_standby`, `test_unknown`) and `updater/tests/test_keys.hpp`, public on
purpose; only binaries built with `SF6UP_TEST_KEYS` trust them (`update_test.exe`, `update_e2e.exe`, the Manager's test build), and
those trust nothing else.

**Which updater checks.** An updater before 11 never fetches the `.sig` and keeps reading the manifest unchecked: the update TO the
first signed release is still run by the old code, without the check. The core and the plugin of that release carry updater 11: from
the next start the election (Who runs it) makes that copy run, and it reads only signed manifests. So the first signed release must
ship a rebuilt **Native Core and Slots Loader plugin under new versions** (the updater offers only a newer version): a player who gets
neither stays on the unchecked path. `sign_manifest.py` names every program of a release whose updater does not check signatures.
The off switch is unchanged; a release with **no manifest** is still the kill switch (nothing offered by any updater).

## Publishing a release

1. `make_bundle.py` writes `manifest.json` and `manifest.json.sig` (`sign_manifest.py`: signed with the active key, verified at once
   with `build\sf6sign.exe verify`); it stops when either fails. `build.bat sign` first when the tool is older than its sources.
2. Create the release as a **draft** with every asset, `manifest.json.sig` included (`gh release create <tag> --draft ...`).
3. Download the draft's assets (`gh release download <tag> -D <empty folder>`), compare every sha256 with the local files, and run
   `build\sf6sign.exe verify <folder>\manifest.json <folder>\manifest.json.sig`: it must print `valid`.
4. Only then publish it (`gh release edit <tag> --draft=false`).

Never publish a release that has a `manifest.json` without a valid `manifest.json.sig`: every updater 11 reads it as no manifest and
offers nothing, while the updaters before 11 still read it unchecked. A release without `manifest.json` (and its `.sig`) stays the kill
switch. A release published after a newer one was seen by a player (the newer one deleted) offers nothing to that player: the next
release must have a higher version.

## What happens

1. At start (a worker thread): a swap that stopped in the middle is undone (`swap_journal.json`), the manifest is fetched with its
   signature (updater 11: checked first, see Signing), the installed packages (their main DLL in the game folder) are compared with it. The Slots Loader is left out when ZZtaii's Slotsloader Manager
   installed it (`common/manager_mode.hpp`: the Manager owns those files, and a plugin of another size or other bytes would end its Manager mode).
2. Something newer, at the main menu (a screen held 5 s, no battle, replay or training loaded, no message box of the game's up): the box
   lists the release and each package `old -> new`, with three buttons (the game's Yes / No / Cancel box, the third button's word
   replaced by ours); a package new to the player reads `name version (new)`. **Yes** installs; **No** (Back too) does nothing,
   the next launch asks again; **Ignore** never offers that release again (`ignored_suite_version`); a later release asks again,
   but never again for the packages the box offered as new (`declined_new`). A failed install says why in a box with one OK button and
   is offered again at the next launch.
3. The install, off the game thread: each zip downloaded to `staging/zips`, its size and sha256 checked (a mismatch stops everything,
   nothing changed); extracted to `staging/tree`, every entry checked first (`classify_entry`: one refused entry and nothing is
   written); every `.dll` / `.exe` checked against Smart App Control (`LoadLibraryExW(DONT_RESOLVE_DLL_REFERENCES)` on the staged file,
   under a name of its own: error 4551 = blocked, the update stops and says which file); then the swap: each changed file of the game
   folder renamed `<name>.old-<installed version>`, the new one moved in its place (same volume: renames), all or nothing.
   While it lasts, the game's own ticker (the strip on the left side of the screen, the one of the Recording Manager's drill
   downloads) says where it is: `Downloading SF6 OVERDRIVE EDITION 1.34.0: 42%`, then the install's line. One strip, kept on screen the whole
   time: each frame the host puts the request's `ElapsedSecond` back to zero (the game takes a strip away at `DisplaySecond`) and
   rewrites the text of the strip's `via.gui.Text` when the percentage changes (`update_game.cpp`, `ticker_keep`); the strip leaves by
   itself 3 s after the install. All of it on the game thread: the same calls from the render thread crash the game. A ticker that
   cannot be used is logged and the install goes on without it. The ticker's hook is placed at the start, and only in a session that
   can install: with the off switch, or on the Slotsloader Manager's installs (`check_allowed`), the game's method is not hooked. Since updater version 2 (suite 1.34.0): the update TO 1.34.0 is run
   by the installed updater, without the strip.
   Once the swap is done, the zips are moved to `downloads/` (`keep_downloads`), for the players who install with Fluffy Mod Manager
   (it keeps its own copy of each zip, and puts the old version back when the mod is re-enabled): the last zip of each package
   there, the one before it moved to `downloads/previous_version/` (in place of an older one: two versions at most; a package's zips
   are told by their name without the version, `asset_family`). Keeping them never fails an install. Since updater version 3
   (suite 1.36.0).
4. A box offers the restart, with a third button, **Show zip**: Explorer on `downloads/`, the newest zip selected
   (`show_downloads`), then the box comes back. Yes: `cmd.exe` (Windows' own) is started, waiting for the game's process to end (2 minutes at most), then
   runs `start "" "steam://rungameid/1364780"`; the game window gets `WM_CLOSE`, as from its close button. No: the new version applies at
   the next start.
5. At the next start, once the game reaches the main menu (the new version runs), the `.old-*` copies are deleted.

What a package zip may write: the loader's three files at the game's root, `reframework/plugins/*.dll`, files under
`reframework/data/<folder>/`, and only the top level of the mod folders (their README, the audit tool, the empty character folders,
which are made when missing and never emptied). Not written: the zip's own `modinfo.ini` and `README.txt` (Fluffy Mod Manager's), a
player's token (`identity.json`), anything under `reframework/data/SF6_Update_data/`. Kept when the player has one (never replaced):
`reframework/data/SF6_CRSMNative_data/settings.json` (the Recording Manager's owners), `reframework/costume_mods/settings.ini`. Files
a package does not ship are never touched, and files a new version no longer ships are not deleted.

## Files

`reframework/data/SF6_Update_data/` of the game folder: `state.json` (`check_for_updates`, `ignored_suite_version`,
`pending_cleanup`, and since updater 10 `declined_new` / `seen_installed`, package ids; since updater 11 `highest_verified_suite`;
other keys are kept), `update.log`, and only during an install `staging/` and `swap_journal.json`.
**The Slotsloader Manager's installs**: when ZZtaii's Slotsloader Manager installed the Slots Loader (`common/manager_mode.hpp`), the
game fetches nothing: its players update in the Manager. The Manager installed it when its `manager_installs.json` lists the
plugin at the size it has on disk and, when the entry gives a `sha256` (the Manager writes one), with the plugin's SHA-256: a loader
installed again by hand or by Fluffy Mod Manager over the Manager's is the player's again, unless it is byte for byte the same file.
`update.log` says in one line what decided whenever the list is there (`manager_installs.json: the plugin's size and sha256 matched:
installed by the Slotsloader Manager`, or `...: normal mode`). `"check_in_manager_mode": true` in `state.json` turns the check on for
them; the module never writes that key. With the check on in that mode, a package whose main DLL the Manager's
`manager_installs.json` lists at the size (and `sha256`, when given) it has on disk (the Native Core installed by the Manager, say)
is left out like the Slots Loader: replacing it would leave the Manager's record of the file wrong. The Manager, outside the game, still looks
at the latest release, with the same rule for the Manager's packages. Outside Manager mode nothing of this applies: the check
and the offers are what they were.

**Off switch**: `"check_for_updates": false` in `state.json` (create the file with `{ "check_for_updates": false }`): nothing is
fetched; a half-done swap is still undone and old copies still deleted.

## Fluffy Mod Manager

Fluffy keeps its own copy of each package zip and lists the files it installed (`Games\SF6\installed.ini`: the mod's name and its
files' paths, no sizes or hashes). Replacing those files in place does not break its uninstall (it deletes those paths and puts its
`_FMMBACKUP` files back). But re-enabling the mod in Fluffy writes the old zip's files back, and the updater then offers the update
again; the success box says to replace the zip in Fluffy too. A file a new version adds is not in Fluffy's list and stays after
Fluffy uninstalls the mod.

## Tests

`updater\tests\build_update_tests.bat` then:

- `build\update_tests\update_test.exe --work <folder>`: versions, the manifest as hostile input, the plan, zip slip, the swap failing
  at each step, a locked file, the journal of a crash, the clean-up, the ignored release, the off switch, the restart's waiter run on a
  real short process; packages new to the player (`offer_new`, `requires` met / pulled in / not met, declined, removed, Manager
  mode, a fresh install for real: a bad hash, a swap failing half way, the next start); updater 11: Ed25519 against RFC 8032's
  vectors, the keys (two release keys, the test seeds), the `.sig`'s text, a valid signature, a tampered manifest, a tampered
  signature, a missing `.sig`, the standby key, an unknown key, a test key against the release keys, an unchecked manifest and an
  unverified plan refused, an older signed manifest replayed, a zip changed on disk between its check and its unpacking. Both test
  binaries are built with `SF6UP_TEST_KEYS`.
- `python updater\tests\run_e2e.py --old build\release_<a> --new build\release_<b> --work <folder> [--fetch]`: a fresh install of
  release a in a fake game folder, updated by the updater's own code from local copies of release b's zips, compared with a fresh
  install of b (a package new in b is part of it when its entry says `offer_new`); the manifests written again and signed with the
  test key (`build\sf6sign.exe`), then refused when changed after signing, without `.sig`, signed by an unknown key, and a's own
  signed manifest replayed over the updated folder. `--fetch`: one real download of a release asset, checked against the digest the
  GitHub API gives, and the real latest manifest with its `.sig` against the release keys (a release before signing must read "no
  manifest", a signed one "signed by the active / standby release key"). 1.51.2 -> 1.52.0 (28/11): the Native Core updated and
  Training Lab added, the tree identical to a fresh 1.52.0 install. 1.70.0 -> 1.70.1 (09/12, updater 11): passed.
- `python tools\sorter\tests\manager_install_test.py --exe build\update_tests\SF6_OVERDRIVE_Manager_testkeys.exe ...`: the Manager's
  installs and its own update from signed manifest files, then its signature cases (part 9).

To watch the strip on a fast line: an empty `slow_download.txt` in `reframework/data/SF6_Update_data/` holds the download at about
250 KiB/s (a test knob; delete it afterwards).

## Trying the popup in the game without publishing a release

The address is fixed: no file points the updater elsewhere, so the test uses the real latest release. Since updater 11 the manifest
uploaded in step 1 needs its `manifest.json.sig` beside it (`python packaging\sign_manifest.py --release build\release_<v>`, the
active key), or the updater reads nothing.

1. Give the latest release a manifest: `python packaging\make_manifest.py --release build\release_1.31.0 --version 1.31.0`
   and upload that `manifest.json` to the v1.31.0 release (with its zips already there). Players' current DLLs never read it.
2. Build the core and, with `kPackageVersion` set to `1.26.0` in `plugin/src/version.hpp` (a local change, not committed), the plugin:
   `build.bat core`, `build.bat plugin`; check both against Smart App Control.
3. Game closed: put `build\core\sf6core_native.dll` and `build\SF6_CostumeSlotsNative.dll` in `reframework\plugins\` (keep the
   current ones aside).
4. Start the game; 5 s after the main menu shows, the game's box offers `SF6 Slots Loader 1.26.0 -> 1.26.1` (the core runs the
   updater: `[update]` lines in `reframework\data\sf6core\sf6core.log`, and `reframework\data\SF6_Update_data\update.log`).
5. **No**: nothing is written, the next launch asks again. **Ignore**: `state.json` gets `"ignored_suite_version": "1.31.0"`; the
   next launch offers nothing. Empty that key to be asked again.
6. **Yes**: the release's `SF6_SlotsLoader_v1.26.1.zip` is downloaded and installed (`SF6_CostumeSlotsNative.dll.old-1.26.0` kept),
   then the restart box: Yes closes the game and Steam starts it again about 8 s after it is gone. At the main menu of that launch the
   `.old-1.26.0` copy is deleted, and nothing is offered (the released 1.26.1 plugin reports no version, the core 0.9.10 is current).
   Done on 2026-11-11 with the v1.31.0 release (Yes, the restart, the clean-up, Ignore).
7. The plugin as the host: the same with the test plugin and no `sf6core_native.dll` (`update:` lines in `reframework\data\SF6_CostumeSlots_data\native_log.txt`).
