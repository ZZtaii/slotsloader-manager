# Check a mod without opening Slotsloader Manager

`Slotsloader CLI.exe` is the command-line companion of **Slotsloader Manager** (2.4.0; called SlotsLoader Manager until 2.5.8 and SF6 SlotsLoader Installer before 2.1.0). It is built from the same source and uses the same `Data` folder beside it.

Keep `Slotsloader CLI.exe.config` beside `Slotsloader CLI.exe`. In PowerShell:

```powershell
& '.\Slotsloader CLI.exe' list-options '<library>\My mod.zip'
& '.\Slotsloader CLI.exe' test-mod '<library>\My mod.zip' --json '.\check.json'
```

`list-options` prints component IDs, defaults and file counts. `test-mod` builds the GUI's composition, checks required choices and character identity, reads the selected payload, validates ZIP CRC/size limits, and records SHA256 hashes. It does not install anything. RAR/7Z use the installed 7-Zip, else (or when it is older) the Manager's own copy, downloaded when first needed; override with `--sevenzip 'C:\path\7z.exe'`.

For bundles, choose options explicitly with repeated `--select '<ID>'`, or save an ordered array of IDs and pass `--selection '.\selection.json'`. The empty string is a valid root ID. Later options override earlier ones; main files apply first. An installed `.slots-installer.json` is accepted if its source matches. Missing options and an empty selection fail. Leaving out what the mod marks as needed (a required group, a parent, main files) installs with a warning naming it. Defaults do not guess a skin/outfit choice.

Use `--character 'A.K.I'` or `--character esf013` to resolve ambiguity; this does not retarget assets. Use `--json -` for machine-readable stdout. A report file must be new and outside the source/game. Exit codes: **0** passed, **1** validation failure, **2** invalid arguments, **130** Ctrl+C cancellation.

`install-extra`, `list-extras`, `uninstall-extra`, `material-update`: Extra outfits and the material repair; see `--help`.

A mod with options for several fighters (1.8): `install-extra` puts one outfit in for each, and `--character` installs only that fighter's part. `test-mod` checks all of them, or with `--character` the one.

## Run the actual loader

```powershell
& '.\Slotsloader CLI.exe' test-loader '<library>\My mod.zip' `
  --selection '.\selection.json' `
  --loader 'C:\Tools\costume_loader.exe' `
  --game-root '<game folder>' `
  --sandbox 'C:\SF6-tests\new-check' `
  --json '.\native-check.json'
```

The sandbox must be **new**, separate from the mod/game, and free of links/junctions. The tool copies the composition and installed loader metadata there, then runs the specified native executable with the original base PAK as read-only input. It retains generated PAKs, `outfits.json`, logs and a native report. The game is not launched; its loader is not replaced.

The report names the actual loader build/hash and omitted DLC PAKs. Input checks compare original metadata hashes, sandbox asset hashes, and the base PAK's header/index hash, length and timestamp. The base comparison is not a full-content hash. A pass means that loader accepted the isolated composition; it does not prove visual correctness, every dependency, or compatibility with all other active mods.

The current native executable accepts paths through the Windows ANSI code page into 260-character buffers. The CLI rejects unsupported sandbox/base-PAK paths up front. Ordinary `test-mod` and install paths retain Unicode/long-path support.

## Replace original from the command line (2.0.0)

These commands use the same engine, `Data` folder (beside the executable) and safety checks as the app window:
- Every change refuses while SF6 runs, except loose-method changes to `natives` files only. Since 2.1.0 an open external mod manager only blocks PAK method changes (PAK entries or a conversion to the PAK method: both managers edit the same PAK); loose and tool-mod changes and REFramework config edits go ahead, with its `installed.ini` read again first.
- An interrupted change is completed or rolled back before the next one.
- `--game` defaults to the game folder in Settings.

```powershell
$game = '<game folder>'
& '.\Slotsloader CLI.exe' replace-status --game $game
& '.\Slotsloader CLI.exe' replace-plan '<library>\Cammy C2 Barefoot Colors.zip' --game $game --method pak
& '.\Slotsloader CLI.exe' replace-install '<library>\Cammy C2 Barefoot Colors.zip' --game $game --method pak --name 'Cammy colours'
& '.\Slotsloader CLI.exe' replace-uninstall 'Cammy colours' --game $game
& '.\Slotsloader CLI.exe' replace-restore-all --game $game --yes
& '.\Slotsloader CLI.exe' replace-method --game $game                     # show the method and loader state
& '.\Slotsloader CLI.exe' replace-method --game $game --set loose --yes   # converts installed replacements
& '.\Slotsloader CLI.exe' replace-method --game $game --set auto          # back to the automatic default
& '.\Slotsloader CLI.exe' preset-map '<manager folder>\Games\SF6\Presets\zz.prt'
```

| Command | What it does |
|---|---|
| `replace-status` | Prints the base PAK (entry count, fingerprint, zeroed entries, and the entry-table SHA-256 with its 16-character prefix), each DLC PAK's zeroed entries, the `natives` folder file count, the method and REFramework loader state, tool status, external mod manager detection, installed replacements and game-file status. Since 2.1.0 also `App data:` (the Data folder in use), `Backups: N recorded, M missing on disk (first: <path>)` with the stored copies that are missing, and `Relocation:` (recorded paths that point to a previous app folder and resolve in this Data folder, paths missing in both places, or a copied folder that is still in use). Read-only. |
| `replace-plan <source> [--select <id> ...]` | The health check. Lists what the mod replaces, the fixes, warnings (since 2.0.1 including other installed mods for the same outfit or files, with counts) and every PAK row the PAK method would invalidate. It only writes a temporary folder; `--json <new.json\|->` saves the report. |
| `replace-install <source> [--select <id> ...] [--name <name>] [--yes \| --no-loader]` | Installs a replacement or tool mod. `--method loose\|pak` applies when nothing is installed yet. With the loose method, REFramework's loader off and `natives` files in the selection, it fails unless `--yes` turns on `LooseFileLoader_Enabled` (recommended; the config is backed up first) or `--no-loader` installs with the loader off (the game ignores those files until it is turned on). Tool-only mods need neither (2.1.0). |
| `replace-list`, `replace-enable`/`-disable`, `replace-move`, `replace-install --update` | Load order (#1 wins), on/off, moving, update in place. See `--help`. |
| `replace-uninstall <id prefix\|name>` | Uninstalls one replacement and restores what it replaced. A copy goes to `<store>\.removed`, but the app deletes such copies at its next start (there is no Recover window since 1.0.1), so reinstall from the mod's source to get it back. |
| `replace-reapply` | Re-copies files and re-invalidates entries after a game update or a Steam file check. |
| `replace-keep-changes [<path> \| --all \| --mod <id or name>] [--check-again]` | (1.0.22) Keeps a changed installed file as it is: it is no longer reported, `replace-reapply` leaves it, and it is still removed with its mod. `<path>` one file, `--all` every changed file that can be kept, `--mod` every file of one mod (also after its updates). `--check-again` undoes it. Without arguments it lists what can be kept and changes nothing. Never for files under `natives`, patch PAKs or Slotsloader's files. |
| `replace-restore-all --yes` | Removes every replacement and tool mod this app installed and restores the original PAK entries and files. |
| `replace-cleanup [--yes] [--permanent]` | (1.5) Gear → Restore → Clean up game files: without `--yes` lists what would happen and changes nothing. With it, turns outfit mods off (and tool mods with files in `natives`; `replace-mods-on` or the banner's Turn mods back on brings them back), puts back game entries other tools invalidated, and moves every patch PAK and the `natives` folder to the Recycle Bin (where the Recycle Bin can't take them, deleted for good only with `--permanent`; a linked folder inside `natives` stays). Refused while the external mod manager lists mods or a game entry can't be proven. `--restore-originals` / `--keep-current` answer a file another tool changed. |
| `replace-mods-off`, `replace-mods-on` | (1.5) Settings → Turn outfit mods off and the banner's Turn mods back on: every replacement, PAK mod and the Manager's Slotsloader off (tool mods stay on), then exactly those back on. |
| `replace-vanilla --yes` | Gear → Restore → Restore game to vanilla: removes every mod the external mod manager installed and this app's mods except its REFramework and Slotsloader (1.0.11), deletes all patch PAKs and the `natives` folder, and restores the game entries mods left invalidated. Extra outfits stay. No Undo. |
| `replace-method [--set loose\|pak\|auto] [--yes]` | Shows or changes the method; `auto` returns to the default (2.4.1: loose while REFramework's loose file loader is on, else the PAK method). With replacements installed, changing it converts them: PAK → loose restores the entries the app zeroed, and loose → PAK zeroes them. |
| `preset-map <file.prt>` | Shows how an external preset (`.prt`) maps to the configured libraries. Read-only. |
| `variants [--set <source> <label> on/off]` | (2.5.0) Variants of archives and folders dropped into costume_mods: list, or turn one on or off (see below). |
| `linked-outfits [on\|off\|status\|check] [--game <folder>]` | (25 Dec 2026) Settings → Slotsloader → Save space: don't keep big textures twice. `status` is the default, `off` puts every texture back first, `check` puts back what a refresh would. |
| `pak-repair [--yes]` | (2.4.2) Game entries another tool left invalidated (zeroed PAK entries no installed mod owns). A dry run lists each with the hash it would restore and its proof (TOC backup, the mod manager's archive list, or hash(path) between the neighbouring entries); `--yes` restores the proven ones. Refused while SF6 or the mod manager runs. |
| `loader-flags [--menus on\|off] [--show <names>] [--hide <names>] [--others-see outfit1\|outfit2\|outfit3\|outfit4\|drivetech\|random]` | (1.0.19) What this Manager sets for a Slots Loader of the SF6 Mod Suite line that it installed: what its plugin adds to the game's menus, each with its own switch (the Replays tab and both names start on), and the check for updates inside the game, which the Manager always keeps off. `--menus` sets every menu switch at once; `--show` and `--hide` take names separated by commas: `names` (mod names in the costume lists), `options` (costume options in the game), `fighter-settings` (mod name on Fighter Settings), `online-outfit` (Outfit Others See), `replays` (the Settings tab in the Replays menu), `music-volume` (Volume per music track), `training-music` (Training Music Volume), and `battle-damage` (Battle Damage: the game's battle damage in online matches, set directly, not a menu). `--others-see` sets the game outfit other players see in place of an extra outfit; for a fighter whose outfit you don't own they see Outfit 1, and `outfit2` to `outfit4` need a Slots Loader that knows them. Options apply in the order given. Without options, shows each choice and what the game folder holds. Written while SF6 is closed; applies at the next launch. |

Exit codes: **0** success, **1** refused or failed (the reason is printed), **2** invalid arguments, **130** cancelled.

## External mod manager mods and files other tools changed (2.2.0)

```powershell
& '.\Slotsloader CLI.exe' manager-status                      # read-only: manager copies, installed mods (+ shared files), mods uninstalled here
& '.\Slotsloader CLI.exe' manager-uninstall "SF6 Mod Suite"   # 1.0.1: refused: "Uninstall it in the external mod manager." (exit 1)
& '.\Slotsloader CLI.exe' manager-restore "SF6 Mod Suite"     # undo of an uninstall an earlier version made here: files, backups and the installed.ini entry come back
& '.\Slotsloader CLI.exe' replace-uninstall "SF6 Slots Loader" --keep-current        # or --restore-originals
& '.\Slotsloader CLI.exe' replace-restore-original amd_ags_x64.dll                  # the genuine file behind a kept one
```

- 1.0.1: `manager-uninstall` refuses every mod (the external mod manager uninstalls its own), and while that manager has any mod installed `replace-install` refuses everything except Slotsloader (exit 1, "only Extra outfit, Slotsloader and REFramework install here"; 1.0.10: plain REFramework installs too unless that manager installed `dinput8.dll`). `manager-restore` needs the external mod manager and SF6 closed.

```powershell
& '.\Slotsloader CLI.exe' pak-repair          # dry run: game entries another tool left invalidated, each with its proof
& '.\Slotsloader CLI.exe' pak-repair --yes    # restore the proven ones (SF6 and the mod manager closed)
```

- `pak-repair` (2.4.2) lists every zeroed base or DLC PAK entry that no installed mod owns (not the Manager's, not a path in any external mod manager's `installed.ini`) with the hash it restores and how it was proved: `the TOC backup` (Data\pak-backups, same PAK identity), `the mod manager's archive list` (only when it agrees with every other entry) or `hash(path)` (the only known path whose hash lies between the neighbouring entries of the hash-sorted table; paths from the mod manager's installed.ini, its history and its Log.txt, the Manager's records and Slotsloader's vanilla index). Entries it can't prove are listed with the reason and left as they are; owned entries are listed as left alone. `Evidence:` says per PAK which sources match. Without `--yes` nothing changes (exit 0); `--yes` restores the proven entries (`Repaired 2 game entries.`), records them in `Data\pak-repairs\` and exits 1 when nothing can be proven (`Verify SF6's files in Steam`). `replace-status` reports such entries (`2 game entries left invalidated by another tool: re_chunk_000.pak #11886, …`) instead of `Status: OK`.
- When another tool replaced or deleted files this app installed, `replace-uninstall` and `replace-restore-all` without a flag list them with who changed them and exit 1 without changing anything. `--restore-originals` puts the genuine files (or the next replacement's copy) back and keeps the other files in `Data`; `--keep-current` leaves them and keeps the originals restorable. `replace-status` names the changer and lists kept files.
- (1.0.22) A file a tool mod ships under `reframework/data` and rewrites itself while SF6 runs is not a changed file: `replace-status` stays `Status: OK` and adds `Data files updated by their own mod: N (left as they are)`, `replace-reapply` keeps the mod's version, and `replace-uninstall` removes it without a flag. Slotsloader's own files keep the strict check.
## Variants of dropped mods (2.5.0)

An archive or folder you dropped into `costume_mods` can hold several variants. Slotsloader lists them in `reframework\data\SF6_Costumes_Data\variants.json`; the Manager writes your on/off choices to `variant_choices.json` beside it, and Slotsloader applies them at the next SF6 launch.

```powershell
& '.\Slotsloader CLI.exe' variants --game $game                                       # every archive with variants: on/off and the slot each got
& '.\Slotsloader CLI.exe' variants --game $game --set 'Luke/X.zip' 'Blue' off         # turn one off (on turns it back on)
```

- `<source>` is the path below `costume_mods` as `variants` prints it (`Luke/X.zip`); `\` and any case are accepted. The label must be one Slotsloader lists.
- A variant is on unless the file says `false`. An archive's entry is removed when all its variants are on again; other archives' entries are kept. The file is written through a temporary file and a rename.
- Rows show `On at next launch` / `Off at next launch` until Slotsloader has applied a change, otherwise the slot (`Outfit V`).
- SF6 running: the file is still written and the line says `applies after SF6 restarts`.
- No `variants.json` (an older Slotsloader, or SF6 not started since): the list says so and exits 0; `--set` exits 1. An unknown source or label exits 1, bad arguments 2.

## One-click setup (26 Nov 2026)

`setup-tools --game <SF6> [--yes]`: the window's one-click setup. Lists what is missing of REFramework, Slotsloader, Native Core and 7-Zip (for RAR and 7Z); `--yes` installs it (found or downloaded as `loader-fetch` does). Exit **1** without `--yes`, while SF6 runs, or when a step failed.

`uninstall-tools --game <SF6> [--yes]` (1.6): Settings' **Uninstall dependencies**. Uninstalls the Manager's Slotsloader and Native Core; REFramework stays. Exit **1** without `--yes`, while SF6 runs, or when another tool changed their files (`--restore-originals` or `--keep-current`).

## The pinned Slotsloader build (2.3.1)

```powershell
& '.\Slotsloader CLI.exe' loader-fetch                                    # the libraries from Settings
& '.\Slotsloader CLI.exe' loader-fetch --library '<manager folder>\Games\SF6\Mods' --no-download
```

`loader-fetch` finds the one Slotsloader build the app installs (1.0.19: the approved entry of `dependencies.json` when the Manager was built):
0. the copy bundled with the Manager (`Slotsloader\<asset>` beside the exe, 2.5.9) if it verifies;
1. a file in a library (top level, any name) with that SHA-256 (only files of exactly that size are hashed);
2. else `Data\downloads\<asset>` if it still verifies (a copy that doesn't is deleted);
3. else it downloads it over HTTPS (system proxy, redirects only to HTTPS, 30 s time-out, Ctrl+C cancels) into `Data\downloads\<asset>.part`, stops if it grows past the pinned size, checks size and SHA-256 and only then renames it. `--no-download` skips this step.

It prints the pin, `Hashed N library file(s) of the pinned size.`, `Source: copy bundled with the Manager|library|cached download|download`, `Path:` and `SHA-256:`. It installs nothing. `--library <dir>` (repeatable) replaces the libraries from Settings. Exit codes: **0** found or downloaded and verified, **1** not found with `--no-download` or the download failed (`ERROR: Couldn't download Slotsloader <version>: <reason>. …`), **2** invalid arguments, **130** cancelled.
## Updates (2.4.0)

```powershell
& '.\Slotsloader CLI.exe' update-check                          # installed vs approved Slotsloader, installed vs latest Manager
& '.\Slotsloader CLI.exe' update-check --include-prereleases    # Manager test builds too
& '.\Slotsloader CLI.exe' update-install loader --yes           # download, verify, install Slotsloader in place (Replace mode)
& '.\Slotsloader CLI.exe' update-install manager --yes          # download, verify, replace the 7 app files (Data untouched)
& '.\Slotsloader CLI.exe' update-rollback                       # put back the app files kept before the last update
& '.\Slotsloader CLI.exe' loader-pak-remove                     # Slotsloader not installed: remove its leftover costume pak
```

- Slotsloader (1.0.19): the approved `slots_loader` entry of `dependencies.json` (main branch of ZZtaii/slotsloader-manager); the zip comes only from the Wael3rd/SF6-ModSuite release it names. The Manager: the GitHub Releases API of ZZtaii/slotsloader-manager, tags `manager-v*`. Drafts are ignored; pre-releases only with `--include-prereleases` (or the Settings option). A release is offered only when its `*-portable.zip` has a SHA-256: GitHub's asset digest, else a `SHA256SUMS.txt` in the release; otherwise it is listed as refused.
- `update-check` prints the installed version (Slotsloader: from the zip this app installed it from), the approved Slotsloader and the latest Manager with tag, asset, size and SHA-256, and refused releases.
- `update-install` without `--yes` only says what it would install and exits 1. Downloads go through HTTPS only, are checked (size and SHA-256) before use and kept in `Data\downloads`. Slotsloader is installed over the recorded one at the same priority (the genuine amd_ags_x64.dll backup stays); a Slotsloader that was never installed by the app gets the approved version too. The app update renames the running executables to `*.old` (removed at the next start), keeps the previous 7 files in `Data\updates\previous` and puts everything back if any copy fails.
- `loader-pak-remove` refuses while SF6 runs or while a Slotsloader is installed. `replace-status` lists every patch pak (`Patch PAKs: re_chunk_000.pak.patch_001.pak (generated by Slotsloader, 8724 entries, 1.7 GB)`, another mod's, the stage pak) and says when Slotsloader's pak is left over. 1.0.11: each mod PAK names its owner, `(this Manager's mod 'NAME')` (with `, disabled` and `, empty placeholder` when they apply) or `(the external mod manager's mod 'NAME')`; `(another mod's, left alone)` only when no external mod manager is found. A patch PAK no mod manager lists reads `(leftover: no mod manager lists it, 48.0 MB)`; remove it on the Installed page (Remove PAK), there is no CLI command for it. The empty 16-byte placeholder reads `(empty placeholder)`.
## After moving the app folder (2.1.0)

Move the whole folder (executables + `Data`) with the app closed, then run `& '.\Slotsloader CLI.exe' replace-status` from the new folder. Expect `0 missing on disk`, `Relocation:` naming the previous folder, and `Status: OK`. The corrected paths are saved by the first change or when the app window starts. A backup missing in both places is reported and kept as recorded; an uninstall that needs it refuses without changing anything.
