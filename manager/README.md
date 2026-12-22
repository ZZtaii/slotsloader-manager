# Slotsloader Manager 1.6

A Windows mod manager for Street Fighter 6. It installs mods from your ZIP, RAR, 7Z and folder libraries two ways:
- as **extra outfits** through Slotsloader;
- by **replacing the original** files, like other mod managers, including tool mods such as REFramework scripts and plugins.

**Start:** unzip anywhere and open **Slotsloader Manager.exe** (keep the other files beside it). Windows already has what it needs (.NET Framework 4.8); 7-Zip for RAR/7Z is downloaded by itself if you don't have it. The game and your mod manager's libraries are found for you; change them in Settings.

**Guide with pictures:** [zztaii.com/modmanager](https://zztaii.com/modmanager) shows what the Manager does and how to get started, with the latest downloads.

**Keep the `Data` folder** when you update: it holds your settings and the backups of replaced game files. The whole app folder can be moved or renamed; see [Move the app folder](#move-the-app-folder).

## What changed

- 1.6:
  - Add to outfit takes mods with a file for each outfit, such as a body chain for Outfits 1, 2, 3 and 5: only the picked outfit's own files are added. The list says which files stay out.
  - Install all variants outfits show short names in the game from the first start, without Nexus Mods' file numbers and never two alike.
  - Settings → Game files & replacements → Uninstall dependencies removes Slotsloader and Native Core and keeps REFramework.
  - The Manager warns when a swap mod's base textures (robhal's ORIGINAL TEXTURE FILES packs) aren't installed.
  - Comes with Slotsloader 1.42.0.2: as an extra outfit, a mod's hair keeps its own physics on outfits that borrow their hair from another outfit. Before, it could hang stiff, such as braids on Kimberly's Outfit 5. The first start after updating rebuilds mod outfits once.

- 1.5:
  - Mods with no outfit of their own (sounds, shared parts, game data) open in Replace original, also in an Extra outfit install queue.
  - Stage mods with a REFramework script install as an extra stage; the script is removed with the stage.
  - A stage mod's music option that picks one of the game's songs plays on its extra stage.
  - Textures with a mip table one row too tall are repaired, so the stage no longer loads without them.
  - Replace original warns when a mod's sound is in another format than its sound bank expects: the game may play it silent.
  - When a mod keeps the outfit's mesh in an option of its own, Extra outfit names the option to tick.
  - Leftover files: loose files no mod manager lists show at the top of the Installed page, with Remove files and Undo.
  - Gear → Restore → Clean up game files turns your mods off and moves every patch PAK and the natives folder to the Recycle Bin. Turn mods back on brings them back.

- 1.4.2:
  - Migrate installed mods works when your other mod manager keeps its game settings (the store and game folder) at the top of its installed mod list. Before, migration stopped and said the list was unreadable.
  - Migrate installed mods works when your other mod manager's Mods folder keeps two copies of one mod, and when its list has entries with no files. It no longer waits forever on a save your other mod manager never finished.
  - Migrate installed mods lists mods that need attention first, including every one Start migration finds a problem with. Skip one, several (Shift-click or Ctrl-click) or all of them, and the rest move: skipped mods are uninstalled in your other mod manager with the others, and you install them here yourself.

- 1.4.1:
  - Migrate installed mods brings each mod over as one entry with all the options you had, so its Options tab shows them ticked and you can change them there. Before, every option came over as its own entry. Alternatives your other mod manager installed one over another come over as the one on top, the only one the game showed.

- 1.4:
  - Works with the SF6 update of 17 December 2026. Mods made before it no longer get stuck loading: extra outfits and stage mods are fixed each time the game starts, and mods you installed with Replace original are fixed on install and by Reapply all.
  - Comes with Slotsloader 1.42.0.1: Slotsloader 1.42.0 (Throw Knockdown, Throw Protection and Throw Distance rows, Parry Drive Rush Specials, Custom Room Test Rooms, voice mods as C1, C2... voice choices) with the update fix, and Install all variants makes one outfit per option when a mod's option groups are choices of one another. The first start after updating rebuilds mod outfits and stages once.

- 1.3:
  - The Manager speaks Japanese, Simplified Chinese, French and Spanish, and picks the one your Windows display language uses. Choose another, or English, under the gear's Language menu; the choice stays through updates. The Help is translated too.
  - Translators can try their own translation under Language > Add a translation file. It shows beside the built-in language and stays through updates.

- 1.2:
  - Comes with Slotsloader 1.41.0: builds redo only what changed; stage mods' music options become music list tracks; a mod with versions for several game outfits shows one outfit per look; costume options show on the first pick and long names scroll; an extra outfit without its own weapon shows the game's weapon; a rare crash at game start is fixed. The first start after updating rebuilds mod outfits and stages once.
  - New app icon.
  - A refused replacement says whose patch PAK already has the file.

- 1.1:
  - Comes with Slotsloader 1.39.1: Battle Settings > Online Music plays one of your Music Player playlists online; Master Volume goes up to 20; L2 / R2 set a playlist track's volume; mods that keep textures outside the fighters' folders show the modded outfit; two outfit mods with the same files (two colour versions of one outfit) each show their own name.
  - A new setup starts with "Settings tab in the Replays menu", "Mod names in the costume lists" and "Mod name on Fighter Settings" on. Existing setups keep their choices.
  - Options tab: Reset options and Add-on mode no longer cover Merged files in a narrow window; they take short names when space runs out.

- 1.0.29:
  - Comes with Slotsloader 1.38.0: your Manager names show in the game; Replays AutoPlay, Faster Replay; outfit changes build faster, with less disk space.
  - Older mods whose colours or shine look wrong today (materials made for an older game version, such as Bosch Over Luke) are updated on install and on Reapply. The mod's own settings stay as they are.

- 1.0.28:
  - Comes with Slotsloader 1.31.2: Training's Character Select shows the fighter in 3D with the chosen outfit, Replays > Settings can hide battle damage, added music shows the titles stored in the files.
  - Options of one extra outfit that replace the same file are switched in the game's Costume options. Install all variants has a second way, Install as one outfit, and Add-on mode lifts the choose-one limits. Both ways leave out copies of one look made for other costumes (C1, C2, C3).
  - Name in game (Installed page or Load order) gives an outfit a shorter name in the game's lists. Names for its variant copies and costume options, and the short names the Manager picks by default, show with a coming Slotsloader.
  - Settings: smoother tab switches, one picture per Slotsloader option.

- 1.0.27:
  - Comes with Slotsloader 1.30.2: extra outfits keep their look under a Replace original mod and show borrowed parts (hair, head); music mods; faster outfit rebuilds.
  - Mod library search lists the best matches first under every sort: the fighter's own mods, then names with the word, then partial matches. "ken" no longer finds "2K ENB".
  - Installed page: a search from a scrolled list starts at the top, no rows hidden.

- 1.0.26:
  - Comes with Slotsloader 1.29.1 (a fix in its updater; the Manager keeps updating it as before).
  - Ticking Settings > Slotsloader > "Settings tab in the Replays menu" sets every character to My Own: your replays show the outfit you really wore. Change any character in that tab in the game.
  - Add to outfit and recipes accept parts an outfit borrows from another one: most Outfit 5s wear Outfit 1's hair, Ingrid Outfit 5 wears Outfit 2's head and hair. On extra outfits these parts show with the next Slotsloader.
  - Bundles whose material is only in a Skin Options group: the Assistant asks for that group (or takes its Default) instead of leaving the outfit on the game's material.
  - Command line: replace-list, replace-enable, replace-disable, replace-move and replace-install --update.

- 1.0.25:
  - Comes with Slotsloader 1.29.0: the Random list now works in game, variants that need their main files get them, and outfit colour squares match the outfit.
  - Open folder on the Installed page opens the mod's archive in your library.

- 1.0.24:
  - Load order is back with Wael's Slotsloader: drag a fighter's extra outfits into the order you want.
  - Random list (the dice icon on the Installed page): what a fighter's Random outfit picks, In order or Shuffled, how many times and in which colours, with colour previews. It takes effect with the next Slotsloader release.
  - Drag rows by their grip in Load order, the recipe builder and Added parts; drag replacements on the Installed page into their priority order.
  - Wide lists scroll sideways with the mouse's horizontal wheel or Shift + wheel; Refresh sits next to Clear.

- 1.0.23:
  - One click installs whatever is missing of REFramework, Slotsloader and SF6 Native Core: the line under INSTALL AS, or **Install dependencies** in Settings.
  - Extra stage pictures: Native Core draws them; the Manager installs it, and later updates it when a newer one is approved.
  - A banner says when your other mod manager keeps Replace original off, or must be closed first.
  - Shorter tours; the welcome no longer reads like a mode to choose.

- 1.0.22:
  - Slotsloader 1.28.1: others see an outfit or colour online only if your account owns it; Replays has a My Own costume; V-Rival, Random and Training stage fixes.
  - Extra stage: stage mods install as extra stages (UP / DOWN on stage select, original kept). Search "stage" finds `.pak` stage mods.
  - Older stage mods load again: outdated signatures in their files are fixed on install and on Reapply.
  - Description wording ("choose one") no longer makes a required choice or ticks options; only a bundle's own rules can.
  - An add-on in several library copies is listed once.
  - Replace original warns when the mod will also show on extra outfits made from the outfit it replaces.
  - Turn outfit mods off puts the game's own amd_ags_x64.dll back after a takeover of a hand-installed Slotsloader.
  - Data files a mod rewrites itself no longer say "Game files changed"; **Keep changes** leaves other changed files as they are.
  - Slots with "·" or accents in their name show Loaded again.

- 1.0.21:
  - Slotsloader 1.27.5: Random outfit in Arcade, Training and Versus now gives a real random outfit and colour.
  - Install Slotsloader no longer refuses the loader when SF6_SlotsClean.exe is already in the game folder.
  - Slotsloader is a smaller download (3.1 MB instead of 5.6 MB) and installs without the files the game doesn't need (its cover picture, the preview picture of the game's own title screen, Report a bug, the clean-up and audit tools), also from a zip downloaded by hand. A file the Manager never puts in the game folder is left out with a note instead of stopping the install.

- 1.0.20:
  - Settings > General > Convert RAR to ZIP: turns RAR and 7Z mods into ZIPs, which open and preview much faster. Each ZIP is checked file by file, installed copies, recipes and presets switch to it, and the originals can go to the Recycle Bin at the end. Mods your external mod manager has installed are left out.
  - Mods open faster: a mod named like the open one is read as its add-on only when it says so (AddonFor=), so packs that share one name (robhal's base files) no longer read each other. A mod that takes long shows "Reading…" and its options wait; a slow RAR or 7Z points to Convert RAR to ZIP.
  - Typing "hair" (or hairstyle, custom hair) also finds the mods with hair files, besides the ones named so, in the Mod library and the recipe builder.
  - Save and install of an edited recipe updates the outfit installed from it instead of adding a second one.
  - A pack of base textures for swap mods says to install it with Replace original, which every extra outfit then uses.

- 1.0.19:
  - Slotsloader comes from its author's releases: the Manager offers the version approved for it, checked at start and once a day, straight from any older one. An approval taken back offers Go back.
  - A Slotsloader installed outside the Manager can be installed through it to use its settings.
  - Settings > Slotsloader: updates, what Slotsloader adds to the game, the outfit other players see.
  - Missing requirements are a note, not an error. Colour packs are found by content.

- 1.0.18:
  - Outfit recipes: write an outfit down as its mods in load order, build one in the recipe builder, and install it as an extra outfit or as replacements. Recipes are listed in the Mod library, where each layer and option can be turned off, and a layer can take only some parts of a mod (its hair, for example).
  - Added parts of an extra outfit can be turned off and on, removed and reordered on the Installed page.
  - Load order for a fighter's extra outfits, and Turn outfit mods off to play vanilla for a while.
  - Edit options opens a quick window on the Installed page.
  - What you install last wins: a mod installed again with other options goes to the top, like a new install.
  - Move up and Move down are instant, with Undo. Several selected replacements move, disable or enable together.
  - The Installed list shows replacements in priority order; Uninstall is the last button.
  - Options that replace each other are no longer all ticked; a Required group gets its first option ticked.
  - A mod packed twice in one archive shows its options once.
  - Install all variants includes add-on zips; add-on options are marked.
  - An option with Requirement= goes on top of the option it needs.

- 1.0.17:
  - Slotsloader's outfit PAK no longer stops a replacement from installing, updating or being turned back on when it holds one of its files (Sakura as Ryu installed as an extra outfit and as a replacement, or alongside an Ingrid mod, for example).
  - Includes Slotsloader Fork 1.10.9: an extra outfit no longer covers a replacement's file in game, and Slotsloader rebuilds its outfit PAK when such a replacement is installed, changed or removed.
  - PAK mods keep their load order: an addon's PAK stays above its main mod's, and PAK mods installed one after another always get their own numbers.
  - An interrupted change is only recovered for the game folder it belongs to, and never while another change is running.
  - Faster search on the Installed page.

- 1.0.16:
  - Includes Slotsloader Fork 1.10.8: extra outfits load again while another mod manager replaces Ryu's Outfit 1 colours.
  - Addon zips show their options inside their main mod. Reorder bundle works on RAR and 7Z too.
  - Filters: **REFramework & code** replaces Tool mods.
  - Restoring game files saves a preset first; the crash reporter is always renamed.
  - Faster installs and uninstalls.

- 1.0.15:
  - Edit a ZIP bundle in the Library to group its options and set selection rules. Suggest layout runs locally. Refine with Assistant is optional. Save ZIP writes the reviewed layout to the archive.
  - Uninstall selected replacements from the Library or Installed tab. Report checks installed files, names the mods that supply shared files and shows recorded fixes; it changes nothing. Disable and Enable stay on the Installed page. Extra outfit previews group common colour repairs.
  - Presets install in entry order across archives. Each entry can be left out, and an entry several archives match is chosen in the review. Eligible archive installs can use their library source to save disk space.
  - **Migrate installed mods** in Settings moves your external mod manager's active mods here, in the same order.
  - Character-swap repairs now always run during installation (the Settings switch is gone).
  - Includes Slotsloader Fork 1.10.7 with character-swap resource fixes and a fix for opening Opponent Outfit Settings on fighters with many extra outfits. The Manager also accepts compatible upstream loader packages declaring contract 2 or later.
  - The Windows portable ZIP contains the Manager, its configuration, this README and the loader ZIP. Manager 1.0.13 and later can update in the app. On 1.0.12 or earlier, close the Manager and extract the new ZIP over the existing app folder. Keep your `Data` folder.

- 1.0.13:
  - **One fighter per click.** Clicking a fighter portrait in Filters now shows only that fighter, so you can go from fighter to fighter quickly; before, each click added another fighter. Ctrl+click adds one, Shift+click a range, and clicking the selected fighter again clears it.
  - **Smaller downloads from the next version on.** Future downloads leave out the command-line tool and its guide. This version still has them, so earlier versions can update to it.
  - A shorter start to this README.

- 1.0.12:
  - **Browsing is instant.** Opening a mod no longer shows a progress bar or "Reading…", and the library list keeps taking keys and clicks meanwhile: the mod you stop on opens, and the ones you pass over aren't read. Mods opened this session stay ready while unchanged, and the next RAR or 7Z in the list is read ahead, so arrowing through the library shows the options and preview at once.
  - **The health check waits until you stop on a mod** (about a second), or starts at once when you point at Install or press Space. The footer shows only the result; a check that takes longer shows "Checking…".
  - **Choose-one options:** when a mod's top-level options all replace the same files (lighting levels, for example), they are one choice with nothing preselected, and the queue skips the mod until you choose. An install made with all of them keeps the one that won.
  - **Search `pak`** finds PAK mods on Installed and in the library. With a fighter filter on, mods for that fighter alone come first.
  - **Faster changes with many replacements:** Enable, Disable, priority moves and installs are several times quicker when many files are installed (about 1,000 files in tests: 9.5 s → 1.8 s).
  - **Missing saved options are said, not skipped.** When a mod no longer has an option you saved, Reinstall and preset restore stop and ask you to review its options instead of installing without it.
  - The first start after updating reads each library archive once in the background ("READING n%") to find the PAK mods.
  - An empty Mod library says so, with a link to add your mods folder in Settings → Mod libraries.

- 1.0.11:
  - **RAR and 7Z mods work without installing 7-Zip.** When 7-Zip isn't installed, the Manager downloads its own (7-Zip 26.00, SHA-256 checked) the first time a RAR or 7Z needs it, into its `7-Zip` folder. An installed 7-Zip is still used first, also when it isn't in `C:\Program Files\7-Zip`, unless it is older than the Manager's copy (7-Zip before 15.06 can't open RAR5 archives). In Settings, the 7-Zip field can stay empty ("Automatic"); the line under it says which 7-Zip is used. A path you chose yourself still comes first; the `C:\Program Files\7-Zip\7z.exe` that earlier versions saved by default counts as Automatic.
  - **Credits:** Settings → About thanks BrewedVFX for testing and recommendations, with a link to their page.
  - **Mod libraries:** in Settings, "Libraries" is now "Mod libraries", with a short line under it saying what they are. The replacement store (Settings → Game files & replacements) has one too.
  - **Welcome:** at the first start (and once after updating), a short welcome covers what matters most: using the Manager beside your external mod manager, using it on its own, and what to do when something breaks. Open it again from Settings → General → **Show welcome**.
  - **Help:** gear → **Help** (or F1) opens the in-app Help: searchable articles on setting up, Replace original, extra outfits, the automatic fixes, what to do when something goes wrong (extra outfits don't show, the game won't start, after an SF6 update, leftover PAKs, RAR/7Z) and where the Manager keeps its files. The welcome links to it. The gear menu no longer has Welcome or About (About is the Settings → About tab).
  - **Leftover PAKs show up and can be removed.** A patch PAK (`re_chunk_000.pak.patch_NNN.pak`) that no mod manager lists, for example one the external mod manager left after you uninstalled everything there, still loads in game. The Installed page now lists each one as **Leftover PAK** ("not listed by any mod manager · 48.0 MB"). Select it and click **Remove PAK** to take it out; **Undo** puts it back. Where a higher patch PAK exists, an empty placeholder keeps its number so the PAKs after it still load. Nothing is removed without your click (a PAK you added by hand looks the same), and the removed PAK goes to the Recycle Bin once the Undo is gone.
  - **Restore game to vanilla keeps REFramework and Slotsloader** when this Manager installed them, as its confirmation always said. Before, it removed them with everything else, so extra outfits stopped loading.
  - **Why Replace original is off:** while the external mod manager has mods installed, Extra outfit mode now says above the toggle that Replace is off and how many mods it has. In Replace original, the footer reads "Replace original is off" with a short line on what to do, instead of a cut-off "Cannot install" message.
  - **Saving no longer fails on a busy file.** When another program (a virus scanner, for example) has one of the Manager's settings or record files open for a moment, saving now waits briefly and tries again instead of stopping with "Unable to remove the file to be replaced".
  - **No white flashes at start, and a quicker start.** The window appears once it is fully drawn, instead of showing white blocks for about half a second; any window whose controls are still drawing shows the dark background instead of white. The mod list no longer waits for the My filters counts when no filter is on Only or Hide. Listing a large library is about four times quicker (2,600 mods: 0.7 s → 0.17 s), and the window builds about 40% faster from the second start on.

- 1.0.10:
  - **Presets copy less.** An archive you dropped into costume_mods yourself that is identical to an archive in your libraries is now saved as that library mod instead of being copied. Only archives of the same size are compared, so saving stays quick. Restore puts it back from the library under its own file name, and skips it while it is still installed.
  - **The Presets window says what it copies and why.** After **Save**, the status line says how many items were copied and their size ("1 copied (12 MB), listed below"), and the new preset is selected. Its details start with "N items have no library mod and are copied (size):" and one line per item: **manual drop**, or **not found at** the path where its mod was when it was installed (renamed or moved outside the Manager). Presets saved by 1.0.8 and 1.0.9 show the list too.
  - **Renamed mods are found again.** When you save a preset, a replacement or extra outfit whose mod was renamed or moved outside the Manager (for example `Mod - v1.0.zip` renamed to `Mod.zip`) is linked to the library mod that holds exactly the files it installed. It is then listed instead of copied, and History shows it as renamed. Only mods with a similar name are opened, and their files are compared byte for byte. Files the Manager fixed are fixed again the same way and must then match too. When no mod or more than one matches, nothing changes and the item is still copied: the Manager doesn't guess.
  - **Reapply is hard to miss.** When the game files no longer match your replacements (an SF6 update, a Steam verify), the notice now shows on every page, not only on Installed: a box at the bottom right with **Reapply**, **Show details** and ✕ (back if something else changes). **Launch SF6** says so first; click it again within 15 seconds to start anyway. Nothing is reapplied without your click.
  - **The REFramework line updates by itself.** When REFramework changes outside the Manager (you copy in a new `dinput8.dll`, or another mod manager installs it), the Extra outfit line and Settings show the new build within a couple of seconds. Before, an "out of date" line could stay until the Manager refreshed for another reason, such as the external mod manager closing.
  - **REFramework installs while an external mod manager has mods installed**, like Slotsloader. Only plain REFramework (`dinput8.dll` and its revision note) is let through; a mod that bundles `dinput8.dll` with scripts or plugins still waits. If the external mod manager installed REFramework itself, the line says to update it there and offers no download.

- 1.0.9:
  - **Other costume loaders can see your replacements.** After every install, uninstall, enable, disable or priority change, and at start-up, the Manager writes `reframework\data\SF6_Costumes_Data\manager_installs.json`. It lists each replacement and tool mod in priority order, with its files and patch PAKs. A costume loader that reads it can leave those files alone instead of turning them into extra outfits, without searching your PC for the Manager's Data folder. Slotsloader doesn't need it. The file is only written where a costume loader keeps its data.
  - **Smoother with big libraries and bundles.** Review files builds its rows only when you open it, even for a mod with thousands of files. MY FILTERS match in the background on large libraries, previews you have already seen show at once, and the list refreshes at most five times a second while the library is being read.

- 1.0.8:
  - **MY FILTERS** in the Filters panel: filters you make from keywords. A filter matches a mod whose name or any option name or folder contains one of its keywords (case, spaces and dashes don't matter). Click a filter to show only its mods, again to hide them, a third time to turn it off; right-click for the same choices and **Edit filter**. **+ New filter** and Edit open a small editor under the chips: while you type keywords the list shows what they match. Filters are saved in the Manager's Data and their on/hide state is remembered like the other filters.
  - A ready-made **NSFW** filter (nsfw, nude, naked, topless, bottomless, pubic, futa, see through, …), picked from real mod and option names. Edit or delete it like your own.
  - **Presets are now a list**, not copies: each enabled extra outfit and replacement is saved by its library mod, options, outfit name and order, so a preset takes a few KB instead of gigabytes. Restore installs them again from your libraries, one by one: what is already installed is skipped, and a mod no longer in your libraries, a different outfit in its place or a failed install is listed under the preset while the rest goes on. Only things with no library mod (manual drops) are still copied. Presets saved by older versions keep working; save a new one and delete the old to free the space.
  - **REFramework is checked too.** Slotsloader runs inside REFramework, so the Extra outfit line now says when REFramework is missing, when SF6 hasn't been started with it yet, or when it is older than the build Slotsloader is tested with (REFramework nightly 01432, 11 Oct 2026). Click it to download that build from the REFramework-nightly releases on GitHub (checked against its SHA-256); it opens in Replace original, and **Install** puts it in the game folder. The REFramework it replaces is backed up and comes back if you uninstall it, and a newer pinned build later updates the same install. Settings → Game files & replacements shows the installed build and has the same button. Upscaler builds are recognised and never called old.
  - The mod details column stays compact so INSTALL AS is always in view: REPLACES notes show their headline, and **Scroll to expand** at the right of REPLACES shows they continue. Scrolling down over the column (or clicking that hint) shows everything, each note as a headline with its details under it; the column then scrolls, with a thin scroll bar that shows only while you scroll. Opening another mod makes it compact again.
  - The Installed page's Refresh icon is a clockwise arrow (it looked like a power button).

- 1.0.7:
  - **Faster start.** The Mod library lists every mod at once (2,554 mods in under half a second here) and reads the ones it doesn't know yet in the background while you use the app; the list caption shows `· READING n%`. Fighters, outfits and option folders come first; the names from modinfo.ini (the Name view, option names for Deep search, authors) follow, shown as `· NAMES n%`. A mod not read yet shows **Reading…** on its row.
  - Updating from 1.0.5 no longer reads every archive again: what the library already knows stays, and only the names are read.
  - Fixed: since 1.0.6, a library scan (including the one at start) didn't refresh Replace original installs and "source changed" marks until you opened the Installed page or installed something.

- 1.0.6:
  - **Name · File** under the library search: list mods by their own name (from modinfo.ini) or their file name. **Ctrl+Shift+N** switches. A mod without a name shows its file name in both. The first refresh after updating reads each archive once more to learn the names.
  - Search matches both names, word by word in any order: `viper barefoot`, `barefoot viper` and `cviper` all find `C-Viper-Barefoot.zip`. `juri, barefoot`, `juri,barefoot` and `juri barefoot` give the same mods, and `juri c1` works without a comma.
  - **Deep search** (check box beside the switch) also searches a mod's variant folders and option names: `barefoot` finds a bundle whose Barefoot variant is a sub-folder.
  - Changing a filter scrolls the list back to the top, like a search.
  - **Several mods at once**: Ctrl+click, Shift+click or Ctrl+A in the Mod library opens a queue with **Install N** and **Delete N**, and a row per mod with its result. Each mod installs with its default options; a bundle gets its main files and the default or first choice of each required group, optional variants stay off. A mod that can't install is skipped with the reason, and the rest go on. Delete moves them to the Recycle Bin.
  - **Add to outfit** (Extra outfit mode, beside Install all variants): copy the options you ticked, for example one hair option of a bundle, into an extra outfit you already installed. Exactly those files are added, replacing the outfit's files with the same names; nothing else changes. Edit options and reinstalls of that outfit keep them. Files made for another outfit slot can't go on it; when a mod has a copy for each outfit, only the outfit's own copy is added.
  - **Rename** (F2) follows the switch: with **Name** on it changes only the name the list shows (kept in the Manager's Data; the file and its modinfo.ini stay as they are, and an empty name gives the mod's own name back); with **File** on it renames the archive or folder as before. The rename box is now the size of the row's name.
  - The destination path line under the outfit name is gone.
  - **Refresh** button on the Installed page.

- 1.0.5:
  - **Rename** in the Mod library: right-click → Rename or **F2**, then type on the row. Enter or clicking away renames, Esc cancels. Installed outfits, Install all variants copies, replacements and history follow the new name. Options you were editing stay as they were.
  - The option's version (`v1.0`) shows at the right of its name.
  - `MenuPriority=` orders options as external mod managers do: higher first, an option without one counts as 0. 1.0.4 had it reversed.
  - Portrait art for several fighters counts as a UI mod. A portrait bundle no longer shows under every fighter.
  - Colour-only mods keep their fighter after you open them.
  - Reinstalling an Install all variants copy updates that file, even after the source was renamed.
  - The Manager automatically checks character swaps during installation and reinstallation. It repairs the scene signature changed by the Alex update and certain Mai and Elena physics files when their old versions can be verified against the current game. Slotsloader applies these repairs to extra outfits when it rebuilds them.
  - Bundles **Slotsloader Fork 1.10.4**: the swap fixes above, and an archive briefly locked by a virus scanner is no longer skipped.

- 1.0.4:
  - Clearer option order. In each list: the mod's `MenuPriority=` (lower first) when it sets one; the author's numbering when names start with numbers; otherwise the default option first, marked **Default** (its files are identical to the main files'), single options before groups, small add-ons right after the option they change, then by name. Main files no longer sit between two groups. The order is display only: which files win still follows the order you pick options in.

- 1.0.3:
  - Opening an installed mod in the Mod library ticks the options it is installed with, not the defaults. With **Replace original** you see the replacement's options, with **Extra outfit** the newest extra outfit's (else the other one's). A mod installed with Install all variants still opens with the defaults.

- 1.0.2:
  - Bundles **Slotsloader Fork 1.10.3**. An extra outfit that puts a fighter on another body (Sakura as Ryu uses Juri's body) now gets that body, as its Replace-original install does. Before, it came out on the original fighter's skeleton.
  - Folders that sort mods are listed mod by mod. `Mods\Cammy\<mods>` used to show as one mod with every mod as an option. A folder counts as a group when nothing at its top makes it a mod (no `natives`, `reframework`, `modinfo.ini`, `.pak` or `.dll`), and it holds ZIP/RAR/7Z files or is named after a fighter (`Cammy`, `Chun-Li mods`). Up to two group levels are read. A mod with options in subfolders and its own name (`Gym Cammy\Option 1\natives`) is still one mod.

- 1.0.1:
  - The loader is now called **Slotsloader** too, so the app and the loader share one spelling. The release bundles **Slotsloader Fork 1.10.1** in a `Slotsloader` folder beside the exe. It keeps the patch PAK row free of gaps that could stop the game at a black screen, and treats a patch PAK it can't read as another tool's. It also reads a texture that a Replace-original install switched off from its loose copy. An extra outfit whose own scene lists a different number of parts than the game's (SF5 Sakura over Ryu) keeps its own hair and cloth physics.
  - **Uninstall means uninstall.** Uninstalling keeps no copy: reinstall from the Mod library. Outfits with no library source (manual drops) go to the Recycle Bin.
  - Gear → **Restore** has two choices. **Remove this Manager's mods** removes every replacement and tool mod this app installed, with Undo. Its copies are kept only while that Undo is available. **Restore game to vanilla** removes those mods and also the external mod manager's installs, every patch PAK (other tools' too) and the `natives` folder. It asks first and has no Undo.
  - While an external mod manager has any mod installed, only Extra outfit and Slotsloader install here (and REFramework since 1.0.10), so two managers never change the same game files.
  - **INSTALL AS** remembers your last choice. PAK and tool mods switch to Replace original by themselves, and **Tab** in the Mod library switches between the two.
  - Installed page:
    - an **All · Extra · Installed** type toggle;
    - a character filter with fighter portraits;
    - newest-first sorting, with a short "installed today" on each row;
    - History and Presets as icon buttons.
  - Mods are checked and installed faster. Archives are unpacked in parallel and checksums are faster; for example, a 370 MB health check went from 2.7 s to 0.8 s.
  - A file inside one fighter's folder no longer makes a mod count as "Multiple characters".
  - From 1.0.0, update by downloading 1.0.1 from Releases once: 1.0.0's updater expects the old folder name. Later updates work in the app again.

- 1.0.0 (first public release):
  - Slotsloader Manager is public, together with the loader it installs: the release zip carries Slotsloader 1.10.0, so **Install Slotsloader** works offline.
  - The private development versions before it (internal 2.0.0 to 2.5.9) are summarized in [docs/HISTORY.md](docs/HISTORY.md).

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
- **Moving over**: **Migrate installed mods** (Settings → Game files & replacements) reviews that manager's mods, waits while you uninstall them there, then installs them here in the same order. Or install them yourself with Replace original, or import its preset.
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
