# Slotsloader Manager 1.7

A Windows mod manager for Street Fighter 6. It installs mods from your ZIP, RAR, 7Z and folder libraries two ways:
- as **extra outfits** through Slotsloader;
- by **replacing the original** files, like other mod managers, including tool mods such as REFramework scripts and plugins.

**Start:** unzip anywhere and open **Slotsloader Manager.exe** (keep the other files beside it). Windows already has what it needs (.NET Framework 4.8); for RAR/7Z mods, the Manager offers to install 7-Zip if you don't have it. The game and your mod manager's libraries are found for you; change them in Settings.

**Guide with pictures:** [zztaii.com/modmanager](https://zztaii.com/modmanager) shows what the Manager does and how to get started, with the latest downloads.

**Keep the `Data` folder** when you update: it holds your settings and the backups of replaced game files. The whole app folder can be moved or renamed; see [Move the app folder](#move-the-app-folder).

## What changed

- 1.7:
  - Save space: big textures of extra outfits are no longer kept twice. Settings > Slotsloader has it. Keep your mods in the Mod library, because textures are put back from there when they are needed.
  - VFX mods work on extra outfits, with Add to outfit or as part of a mod.
  - When a mod left out a texture, only that texture is filled in. The mod's part stays.
  - robhal's swap mods work without his ORIGINAL TEXTURE FILES packs. A pack you installed keeps working.
  - More of itsB00's mods work as extra outfits: Mini-dress, Agent, Cow girl etc.
  - The Report says when a mod's model and materials don't belong together, and what fits.
  - A new update notice shows what an update is about before you install it.
  - Slotsloader 1.47.1.4.

- 1.6:
  - Add to outfit takes mods with a file for each outfit, such as a body chain: only the picked outfit's own files are added, and the list says which stay out.
  - Install all variants outfits show short names from the first start, without Nexus Mods' file numbers.
  - Settings → Game files & replacements → Uninstall dependencies removes Slotsloader and Native Core and keeps REFramework.
  - The Manager warns when a swap mod's base textures (robhal's ORIGINAL TEXTURE FILES packs) aren't installed.
  - 7-Zip is no longer downloaded by itself: when it's missing, the Mod library shows an Install 7-Zip button, and Install dependencies takes it along.
  - Slotsloader 1.42.0.2: mod hair on outfits that borrow another outfit's hair no longer hangs stiff as an extra outfit.

- 1.5:
  - Mods with no outfit of their own (sounds, shared parts, game data) open in Replace original, also in an Extra outfit install queue.
  - Stage mods with a REFramework script install as an extra stage; the script is removed with the stage.
  - A stage mod's music option that picks one of the game's songs plays on its extra stage.
  - Textures with a mip table one row too tall are repaired, so the stage loads with them.
  - Replace original warns when a mod's sound is in another format than its sound bank expects: the game may play it silent.
  - When a mod keeps the outfit's mesh in an option of its own, Extra outfit names the option to tick.
  - Leftover files: loose files no mod manager lists show at the top of the Installed page, with Remove files and Undo.
  - Gear → Restore → Clean up game files turns your mods off and moves every patch PAK and the natives folder to the Recycle Bin. Turn mods back on brings them back.

Older versions: [releases on GitHub](https://github.com/ZZtaii/slotsloader-manager/releases).

## Compose an outfit

1. Select a library mod (Ctrl+F, type, Enter opens the top match), use Open archive / Open folder, or drop an archive or folder on the window.
2. Click a main-file or option row to toggle it. Hover changes only the side preview. Enter toggles the focused option (2.4.1; Space now installs); arrow keys navigate/expand groups. Later checked options win file conflicts, with main files applied first.
3. Choose the matching character and an outfit name. This app does not retarget assets to another fighter.
4. Groups marked **Required** get one choice ticked for you. Unticking what a mod needs shows "May not work without ..." under the preview picture; Install still works. The merged files are composed automatically; Review files / Merged files shows the winning files and any required changes.
5. Click **Install** (or press Space), then restart SF6 for Slotsloader to assign its in-game outfit numbers.

The result is `reframework/costume_mods/<Character>/<Outfit name>/natives/...`, with the app's provenance record (`.slots-installer.json`). Sources are preserved. You can install several named combinations from one bundle.

For Goth Juri C1, Main files + Default skin + Regular full outfit barefoot yields 49 files. Ingrid C.C. Barefoot C1 is a single component with 29 files.

## Replace originals

1. Choose a mod, then click **Replace original** under the preview (or press **Tab** in the Mod library to switch between Extra outfit and Replace original). PAK and tool mods switch to it automatically.
2. The health check runs by itself. The inspector and footer show what the mod replaces and any other installed mod for the same outfit; **Report** shows everything, including the fixes it applies. Another variant of a mod you already installed replaces it in place.
3. Click **Install** (or press Space). Start SF6 with **Launch SF6**. With the replacement method on Automatic, the app uses REFramework's loose file loader when it is on and otherwise the PAK method, so the files always show in game.
4. On **Installed**, set the type toggle to **Installed** (replacements and tool mods). From there you can disable, reorder, edit or uninstall it. Uninstall restores the original files exactly and keeps no copy: reinstall it from the Mod library. A mod whose source is gone from your libraries goes to the Recycle Bin instead.

After a game update, the Installed page shows a banner, and every other page a notice at the bottom right (1.0.10). Click **Reapply**, or **Restore original game files** to remove every replacement and tool mod this app installed; **Undo** puts them back. The same action is in gear → Restore → **Remove this Manager's mods** and in Settings → Game files & replacements. Extra outfits and external mod manager installs are not touched. To go further, gear → Restore → **Restore game to vanilla** also removes the external mod manager's installs, every patch PAK and the `natives` folder (no Undo). It leaves REFramework, Slotsloader and your extra outfits alone (1.0.11: also when this Manager installed REFramework and Slotsloader; the external mod manager's REFramework goes with its mods).

If another tool replaced or deleted a file this app installed, the banner says which one. Uninstall still works: choose **Restore original** or **Keep current file** (see What changed, 2.2.0). The originals kept behind such files and the other tools' files that were replaced stay in the Manager's Data folder.

## Switching from another mod manager

- **While the external mod manager has any mod installed, only Extra outfit, Slotsloader, Native Core and REFramework install here.** Replace original, PAK mods and other tool mods wait until it is empty, so two managers never change the same game files. REFramework or Native Core that the external mod manager installed is updated there. Uninstalling, disabling and Restore original game files still work for this app's own mods.
- **Moving over**: on Windows, **Migrate installed mods** (Settings → Game files & replacements) reviews that manager's mods, waits while you uninstall them there, then installs them here in the same order. Or install them yourself with Replace original, or import its preset (on Linux, these are the ways).
- Close the external mod manager before changing game files here. Don't install the same mod in both managers.
- External mod manager features this app does not reproduce:
  - the `pak_mods` folder (a PAK mod installs here as the next patch PAK instead);
  - replacing game executables;
  - the mod categories view (the Filters panel has fighters, REFramework & code and Misc).

## Ask the Assistant

1. In **Settings → Assistant**, paste your Anthropic API key and choose **Save key**. The default model is **Claude Haiku 5.5**; **Claude Sonnet 5.5** is the more capable, more expensive choice. **Test key** sends one tiny request, costing about $0.0002.
2. Open **Assistant** (Ctrl+3), type a request and press Enter. Shift+Enter adds a new line, and **Stop** cancels a reply in progress.
3. Review the **Plan**. Untick anything you do not want, then **Apply selected**. Changes run in order through the same install steps and stop at the first failure. Restart SF6 afterwards.

What is sent to Anthropic:
- Your messages.
- Mod, option and outfit names and descriptions.
- No images: since 2.0.2 preview images are never sent (the option was removed).

Local folder paths are not sent. Mod text comes from downloaded files and is treated as data, never as instructions. Claude cannot change settings, delete presets or backups, or open folders. Uninstalls delete (manual outfits with no source go to the Recycle Bin).
## Manage and recover

Installed includes manual directories and ZIP/RAR/7Z/PAK entries. Actual mappings come from Slotsloader's **last recorded run**, matched by exact source path; one archive may provide several numbers. New/changed outfits show "Restart SF6 to load". Missing/unreadable results remain explicit rather than guessing a slot.

On **Installed**, Ctrl-click or Shift-click to select several rows, or use **Select all** (Ctrl+A). **Uninstall selection** deletes them at once; reinstall from the Mod library. Manual directories and ZIP/RAR/7Z/PAK files, which have no source there, go to the Recycle Bin. An archive row may contain several outfit numbers; removing it removes the whole archive. Search and filters limit Select all.

**Slots of one mod:** two or more extra outfits installed by the Manager from the same mod (and character) show as one row, "<mod> · N slots". Click the arrow (or press Right/Left, or double-click) to expand it; each slot shows its options and Slotsloader's slot. With the row selected, **Uninstall N slots** removes them all in one click; select a slot to remove just that one.

**Variants of a dropped mod:** when Slotsloader splits a manual archive or folder into several variants, its inspector shows **VARIANTS** with one row each: on/off and, for a built one, its slot (Outfit V). A click writes the choice at once; the status says "Blue off · applies at next launch" with **Undo**. While SF6 runs it still saves and says "applies after SF6 restarts". The choices live in `reframework\data\SF6_Costumes_Data\variant_choices.json`; Slotsloader reports what it built in `variants.json` beside it. Outfits the Manager installed are one variant each and have no toggles.

App-managed outfits can also be edited, enabled or disabled. The library's Uninstall outfit action remains limited to managed copies linked to that source. Disabled outfits are kept outside the loader scan tree in the sibling `.slotsloader-installer-disabled` folder. Since 1.0.1 uninstalls and variant switches keep no copy; `.slotsloader-installer-trash` and `.slotsloader-installer-backups` only hold copies from older versions.

The **character** filter opens the fighter portraits, as in the library; pick one or more fighters, and each card counts that fighter's installed outfits.

## Save and restore presets

1. Open **Installed → Presets…**, enter a name, choose what to include (Extra outfits, Replacements or Both) and click **Save**. This saves everything enabled of that kind, regardless of your search, filters or selected rows. Disabled outfits are excluded.
2. A preset is a list: for each outfit and replacement, the library mod it came from, its options, its outfit name and its order. Only an outfit or replacement with no library mod (a manual drop, a mod you deleted, renamed or moved outside the Manager) is copied into the preset. A manual drop that is identical to an archive in your libraries counts as that library mod (1.0.10; archives of the same size are compared byte for byte). A mod renamed or moved outside the Manager is found again by its files when you save, if exactly one library mod with a similar name holds them. After Save, the status line says how many items were copied and their size, and the preset's details list each one with the reason.
3. Later, select the preset and click **Restore**. Everything missing is installed again from your libraries; what is already installed is skipped. Restored replacements go back into their saved priority order. A replacement installed under the same name from another archive or version is skipped and named in the result. A mod no longer in your libraries, a different outfit in the same place or an install that fails is listed under the preset, and the rest still goes ahead. A mod that changed since you saved installs its current version (also listed). A manual drop saved as its library mod comes back under its own file name. Restart SF6 afterward.

Presets live in `reframework/.slotsloader-installer-presets`; keep that folder if you move your game. Presets saved before 1.0.8 hold full copies and still restore as before (they show "full copy" and their size); save a new preset and delete the old one to free that space. **Delete** removes a preset after confirmation. Slot numbers still come from Slotsloader's next run.

## Filter the library

**Filters** (Ctrl+Shift+F) opens the panel beside the list: fighters, REFramework & code (SF6 code only) and Misc, each with its kind chips, Installed and, with several libraries, one tile per library. **MY FILTERS** holds keyword filters you make. Click one to show only its mods, again to hide them, once more to turn it off; right-click offers the same and **Edit filter** (F2 on a focused chip). **+ New filter** opens the editor: a name and keywords separated by commas or new lines. A keyword matches a mod whose file name, own name, the name you typed for it, or any option name or folder contains it, ignoring case, spaces and dashes (`see through` also finds `See-Through`); one- and two-letter keywords must start a word. While you edit, the list shows the matches. The **NSFW** filter comes ready-made; edit or delete it like your own. **Clear** turns every filter off.

## Move the app folder

Close the app first. Then move the whole folder, `Data` included, for example from `<old Manager folder>` to `<Manager folder>`. **Move** it (or copy it and then delete or rename the old folder): while the old folder still exists, the records keep using the files there. Do not move `Data` on its own or leave parts behind.

When it next starts, the app finds the recorded backups and stored copies in the moved `Data`, writes one line about it to `Data\log.txt` and saves the new locations. A backup that is really missing is reported with its path and is never silently dropped. A custom replacement store outside `Data` (Settings) stays where it is. External mod manager folders, the game folder and your mod libraries are not affected by the move.

## Check without opening the app

`Slotsloader CLI.exe` is not in the download; build it from this source (`build.ps1` builds both executables) and put it beside the Manager.

```powershell
& '.\Slotsloader CLI.exe' list-options '<library>\My mod.zip'
& '.\Slotsloader CLI.exe' test-mod '<library>\My mod.zip' --json '.\new-check.json'
& '.\Slotsloader CLI.exe' replace-plan '<library>\My mod.zip' --game '<game folder>'
& '.\Slotsloader CLI.exe' replace-status --game '<game folder>'
```

Bundles need `--select '<ID>'` options or `--selection '<JSON file>'`. `test-loader` additionally takes an explicit native loader, installed game root and **new separate sandbox**. See [docs/CLI.md](docs/CLI.md) for the full command and report scope. Tests never install into the live game.

Extra outfit mode composes loose native costumes. Replace mode installs a PAK-only source as the next patch PAK. Lua and DLL tool mods install as Replace original. A composition/integrity pass does not prove in-game appearance. Native loader tests omit DLC PAKs and say so. No loader/game update is included.

Source: this folder (`src/`). Use `build.ps1` to build both executables and `test.ps1` for isolated fixtures (`-RealArchives` adds the real-library checks, `-Only <names>` runs selected checks; see docs/DEVELOPMENT.md). The owned native loader repository is [ZZtaii/slotsloader-manager](https://github.com/ZZtaii/slotsloader-manager).

## License and third-party notices

Slotsloader Manager is source-available for personal, non-commercial use: see [LICENSE](https://github.com/ZZtaii/slotsloader-manager/blob/main/manager/LICENSE). Linking to [zztaii.com/modmanager](https://zztaii.com/modmanager) or the releases page is always welcome; if you'd like to re-upload the app or include it in a pack, please ask first. Parts adapted from other projects (code ported from Slotsloader, the bcdec texture decoder, the Octicons GitHub mark) keep their own licenses, listed in [THIRD_PARTY_NOTICES.md](https://github.com/ZZtaii/slotsloader-manager/blob/main/manager/THIRD_PARTY_NOTICES.md). The `7-Zip` folder (downloaded when needed) holds unmodified 7-Zip by Igor Pavlov under the GNU LGPL with the unRAR license restriction; its license is `7-Zip\License.txt`, and its source is at [7-zip.org](https://www.7-zip.org).

Fighter portraits and stage names are read at run time from your own installed game and cached in `Data\portraits`; they are not part of this app.
