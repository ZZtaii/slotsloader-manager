<!--
In-app Help (gear → Help, F1). Parsed by src/HelpDocument.cs and shown by the Help page. Format:
  # Group            a group in the topic list
  ## Topic           an article
  > Lead.            one line right after the topic title, shown muted under it
  ### Heading        a heading inside the article
  - Item             a list item
  !! TITLE: text     an accent note card
  plain lines        paragraphs (a blank line ends one)
Inline: `code` for files, folders, commands and setting names; **bold** for UI labels and menu paths;
[[Topic]] links to another topic, [[Topic#Heading]] to a heading in it, [[Topic|shown text]] with other text.
-->


# Start

## Getting started
> What the Manager does, and your first install in a few clicks.

The Manager installs Street Fighter 6 mods from your own mod folders: ZIP, RAR and 7Z archives or plain folders. You choose how each mod goes in under **INSTALL AS**, beside the mod's preview:

- **Extra outfit** adds the mod as a new costume slot through Slotsloader. The original outfit stays in the game.
- **Replace original** overwrites the game's own files, the way external mod managers do. Tool mods (REFramework scripts, plugins, Slotsloader itself) always install this way.

### First start
- On the first start the Manager looks for SF6 through Steam and adds your external mod manager's mod folder as a library when it finds one. What it can't find, the Mod library page asks for: **Choose folder** for the game, **Add folder** for your mods. Both are also in **Settings → General**, where you can paste a path or drop folders too.
- Add every folder where you keep downloaded mods as a mod library.
- Many controls say what they do when you rest the mouse on them, such as the two sides of **INSTALL AS**. This Help opens any time with F1 or **Gear → Help**.

### Your first extra outfit
- Open **Mod library** and pick a mod. Ctrl+F searches, and Enter opens the top match. Ctrl+Shift+C copies the selected mod's path. You can also drop an archive or folder on the window.
- Drag the gap beside the mod list or the details to resize them; double-click it for the automatic width. Windows such as **Load order** keep the size you give them.
- **Filters** shows a tile for each fighter. The slider sizes the tiles (or hold Ctrl and turn the mouse wheel). To see a portrait mod's art on them without installing it, right-click the mod and choose **Use its portraits here**; right-click a tile to go back.
- Search also finds mods by what is in them: `color pack` lists the colour packs (mods that are mostly colour files, whatever their name), and `cmd` lists every mod with colour files, colour packs first.
- Tick the options you want. Groups marked **Required** get one choice ticked for you.
- **Main files** marks an option recognized by its name: ticked for you, but not required.
- To mix and match, untick anything, also what the mod marks as required. A line under the preview picture says "May not work without" and names it, and **Install** still works.
- Under **INSTALL AS**, choose **Extra outfit**. If REFramework or Slotsloader is missing, a button under it installs them; **Install** waits until they are there. If your external mod manager installed REFramework, install or update it there.
- Check **CHARACTER** and **OUTFIT NAME**, then click **Install** (or press Space).
- A mod for several fighters goes in as one outfit for each: **CHARACTER** then reads "All 9 fighters". Pick a fighter there to install only theirs.
- Click **Launch SF6**. New outfits show on the character select screen once SF6 has started.

Using an external mod manager too? Read [[Using it with your mod manager]] next.

## Using it with your mod manager
> Keep your external mod manager if you like: the Manager works beside it.

The Manager leaves that manager's mods alone. Nothing to switch: Extra outfit and Replace original are picked per mod.

### While your mod manager has mods installed
- **Extra outfit** installs work as usual.
- Slotsloader, Native Core and REFramework install here too. If your mod manager installed REFramework or Native Core, update it there instead.
- **Replace original** is off. PAK mods and other tool mods wait too, so two managers never change the same game files.
- The Installed page lists its mods as **External mod manager** rows, marked "uninstall it there". The Manager doesn't uninstall them one by one; use your mod manager for that. Only **Restore game to vanilla** removes them all.

### While your mod manager is open
The header shows "● Mod manager running". While your replacements use the PAK method, PAK installs and every change on the Installed page wait until you close it; a banner at the top of the page says so. Extra outfits, loose-file replacements and new tool-mod installs still go ahead. Removing a leftover PAK and Restore game to vanilla always wait.

### Tips
- Don't install the same mod in both managers.
- Your mod manager's mod folder can be one of your **Mod libraries**, so the same downloads show here.
- **Settings → Game files & replacements → Import external preset (.prt)** brings over a preset from your mod manager. Each row is a preset entry, numbered in preset order; untick a row to leave that entry out. Later entries win shared replacement files. Importing enables the selected replacements at the top of Installed. When several archives match an entry, double-click the row to choose one; until then it is skipped. The same download in two libraries counts as one match.

### Moving everything to the Manager
**Settings → Game files & replacements → Migrate installed mods** moves your mod manager's active mods here as replacements, in the same order. Its mod folder must be one of your **Mod libraries**.

**1. Review.** Mods are listed in install order: a later mod wins shared files. For **Needs attention**, use **Locate archive** or **Locate folder** to pick its download. Then choose **Start migration**: the Manager checks every file against the game and saves the plan. Nothing is uninstalled yet.

**2. Uninstall there.** When it says **Your setup is saved**, choose **Uninstall all mods** in your mod manager and close it. Close SF6 too.

**3. Install here.** The Manager continues on its own: it checks that the game's original files are back, then installs the mods. The last one in the list goes on top of Installed.

- Closed the window? Use **Resume migration** there. Keep the downloads until it's done.
- **Forget plan** deletes the saved plan. Mods already uninstalled there aren't installed again.
- **Can't migrate**: a mod installed as a numbered patch PAK, or with another install method. Uninstall it there first and install it here yourself.

# In depth

## Replace original
> Overwrite the game's own files, with a health check first and an exact restore on uninstall.

Pick a mod and choose **Replace original** under **INSTALL AS** (Tab switches modes in the Mod library). PAK mods and tool mods switch to it by themselves. A mod with no outfit (sounds, shared parts or game data) opens in it too; you can still switch.

### PAK method or loose file loader
Choose in **Settings → Game files & replacements → Replacement method**:

- **Automatic** (the default) uses the loose file loader if it is on when your first replacement goes in, otherwise the PAK method. All replacements share one method.
- **REFramework loose file loader** puts the files in the game's `natives` folder and changes no PAK. SF6 only reads them while the loader is on. If the loader is off when you install, the Manager uses the PAK method instead and says so.
- **PAK method** works without REFramework. It invalidates the game's PAK entries for the replaced files and puts them back exactly on uninstall.
- A mod that is only a `.pak` file is added as the next patch PAK.

Changing the method converts installed replacements; **Undo** converts them back.

### Replace original and extra outfits
An extra outfit is made from one of the fighter's outfits and uses that outfit's own files wherever it doesn't bring its own. A replacement over that outfit shows on those extra outfits too. The Report warns and names them; to leave them as they are, install the mod as an Extra outfit instead.

### Priority and conflicts
- On the Installed page, **Filters → Replacements** lists replacements and tool mods in priority order: **#1** is on top and wins files that several mods share, like the mod loaded last in other mod managers. What you install last goes to #1; drag a row, or use **Move up** and **Move down** (the row moves at once and the order is saved a moment after your last click).
- Before you install, **REPLACES** in the inspector and the footer name any installed mod for the same outfit. The link **Uninstall 'name'** removes that other mod.
- The **N shared files** chip on the Installed page shows which mods share files and which one wins.
- Installing another option set of a mod you already installed replaces it and puts it at the top. **Reinstall** after the source changed keeps its place.

### The Report

For an **extra outfit**, Report inspects the selected files when you open the preview. **Fixed automatically** groups automatic repairs by type. The colour-file row counts affected files and outdated signatures. Expand a row for the exact paths and individual findings. Expand the file counts to see which files have no known patch and which are outside those checks. In **Installed**, Report reads the current outfit files, shows verified swatch rebuilds from newer installs, and flags missing or changed files. Slotsloader applies its own repairs when it builds the slot.
The check runs by itself, and the footer says "Ready to install" or "Cannot install" with the first problem. Click **Report** for the full report: problems, other mods for the same outfit, warnings, fixes and notes. **Re-check** runs it again.

### Reapply and uninstall
Archive installs keep one active extracted copy in the game. The Manager keeps disabled, overridden and repaired files in its replacement store. To convert older installs, open **Settings → Game files & replacements → Reclaim space**. It says how much it can free and asks first. The Manager checks the archive, installed file and stored copy before freeing space. This one-time option disappears after cleanup finishes successfully.

You can rename an archive in the Mod library. If you move or rename it outside the Manager, add its destination library in Settings and refresh. The Manager reconnects a unique archive with the same contents. A repair can use any identical copy, but to reconnect the mod to one of two identical copies, keep only one in the configured libraries and refresh again. Deleting an archive leaves the installed mod playable. Repairing a lost game file may then require the original download.

On the Installed tab, **Report** checks the selected replacement’s deployed files, names the mods higher in the list that supply some of its files, and shows fixes recorded at install. It changes nothing. **Disable** takes a mod out of the game and keeps it; a disabled mod shows **Enable**.

After an SF6 update or a Steam file check, the game-files warning offers **Reapply**. You can also use **Settings → Game files & replacements → Reapply all**. Uninstall restores the original files exactly and keeps no copy, so reinstall from the Mod library to get the mod back.

### SF6 Mod Suite

Wael's all-in-one ZIP has a box for each feature: Recording Manager, Color Mod, Custom Combos, Training Lab and Zen Mode, with the smaller parts set in under them. Tick what you want and press **Install**. To change it later, change the ticks and install again.

- Your REFramework stays as it is. The suite's copy is never installed.
- Slotsloader and Native Core have a box only when the suite's copy is newer than yours, or you have none. Each is installed on its own, and Slotsloader stays in Manager mode.
- **Offline only** stops everything the suite does online. The game's own online play stays as it is. In the game, it is **Disable Online** in Options > Interface > Other Settings. It stays as you set it when you uninstall the suite.
- A newer ZIP of the suite updates the installed one and keeps your ticks.

## Automatic fixes
> What the Manager repairs in older mods as they install.

Every **Replace original** install gets these fixes in the copy it installs. The mod in your library is never changed.

- Colour files with a type signature from before a game update get the current signature.
- Colour files in the 2023 layout are converted to the current layout.
- Textures with the old `.tex.143230113` suffix, and meshes with an older suffix, are renamed to the current version.
- Texture mip tables with a wrong row pitch or levels sized from a rounded-up height are repaired, in extra stages too.
- A texture that is SF6's own picture at a lower resolution is swapped for SF6's sharper one. A mod's own pictures stay as they are.
- Outdated select-screen colour swatch files are rebuilt from the game's current file, keeping the mod's colours.
- Stage and scene files with a type signature from before a game update get the current one, inside the mod's `.pak` too, when the game's own files show the layout is unchanged, in extra stages too.

### Where you see them
The footer counts them ("3 auto-fixed"). The Report lists them under **Fixed automatically** and per file. On the Installed page, a replacement's details list each file with its fix.

### When a file can't be fixed
The Report shows a warning instead, such as "Broken texture mip table…; could not be repaired, may not load" or "Older layout of … left as it is; its colours may not load". Warnings don't block the install. They tell you which part may not show in game.

### Extra outfits
Slotsloader repairs extra outfits itself, at every SF6 start where something changed, in the files it writes to its own PAK. The Manager also rebuilds outdated select-screen colour swatches in the copy it installs. The mod in your library is never changed.

The Manager doesn't change mods your external mod manager installs; any fixes they get come from that manager. The colour swatch rebuild and the character-swap repair below are only in SLM.

### Character-swap repair
The Manager automatically checks character swaps during installation and reinstallation. It repairs the scene signature changed by the Alex update and certain Mai and Elena physics files when their old versions can be verified against the current game. Slotsloader applies these repairs to extra outfits when it rebuilds them.

## Extra outfits
> New costume slots through Slotsloader, with the original outfits left as they are.

### Before you start
Extra outfits need REFramework and Slotsloader in the game folder. In Extra outfit mode, a button under **INSTALL AS** shows while either one is missing or out of date, and **Install** is off while one is missing. One click on the button installs whatever is missing of REFramework, Slotsloader, Native Core and 7-Zip (for RAR and 7Z mods); if your external mod manager installed REFramework, a line there says to update it there. **Settings → Game files & replacements → REFramework and Slotsloader** has the same button. **Uninstall dependencies** there takes the Slotsloader and Native Core this Manager installed out again, if you only replace outfits. REFramework, your mods and your extra outfits' files stay; **Install dependencies** puts them back.

### Slots and the outfit name
- **CHARACTER** is the fighter the mod is for. The Manager doesn't move a mod to another fighter.
- **OUTFIT NAME** is the slot. Each name is one folder in `reframework\costume_mods\<Character>\<Outfit name>`.
- Installing under a name that fighter already has updates that slot. A new name adds a slot, so several variants of one mod can sit side by side. Hover over the name or **Install** to see which ("Updates this slot." or "Adds a new slot."). A different mod whose name is already taken (an edited copy of a zip) gets the name with " 2" added, so it sits beside the first one; type the first one's name to replace it instead ("Replaces this slot, installed from …").
- The Manager suggests a name from the mod and your ticked options. Type your own to keep it.
- **Reset options** puts the mod's default ticks back.
- Slotsloader numbers new slots the next time SF6 starts. Until then the Installed row says "Restart SF6 to load".
- Slotsloader shows up to 100 extra outfits per fighter.

### Install all variants
For an archive with several options, **Install all variants** copies the whole archive into `reframework\costume_mods\<Character>\`, as if you dropped it there yourself. Slotsloader then builds usually one outfit per combination (up to 50 per mod). Mods made for an external mod manager get one per shape option.
When a ZIP mod shows options from an add-on archive (marked **Add-on** in the list), the copy includes them, so their combinations are built too. Right-click an option to open its archive in Explorer.

### Options to switch in the game
Ticked options that replace the same file (several knives, for example) go into one extra outfit together, switched in the game's **Costume options** (also from matchmaking); the last one ticked is worn first, **None** gives the outfit's own. The footer counts the choices. **Costume options in the game** (Settings > Slotsloader) is always on: these outfits depend on it.
- **Add-on mode** (beside **Reset options**): tick several options of a choose-one group; main files can be unticked too.
- The arrow of **Install all variants**: **Install as one outfit**, every option switched in the game, with a preview. The button then does the way you picked last.
- **Add to outfit** makes options that share a file one choice of that outfit.

### Name in game
Select an extra outfit on **Installed** (or a row in **Load order**) and click **Name in game** (or press **F2**). It sets short names for the outfit, its **Install all variants** copies and its costume options rows and options (with **Mod names in the costume lists** on), from the next SF6 start. Copies, rows and options get short names by default; an empty box keeps the name shown in grey.

### Extra stage
A stage mod opens with **INSTALL AS** showing **Extra stage** (needs Wael's Slots Loader) and **Replace original**.
- Stage pictures need SF6 Native Core; without it stages load with the game's pictures. A button under **INSTALL AS** installs it.
- Each ticked option becomes a variant of its stage: UP / DOWN on the stage select picks it, and the original stays a choice. A whole new stage gets its own cell in Battle Settings, Training and Replays.
- One option starts ticked; with several, tick the variants you want (all of them if you like).
- **Play** beside an option's name plays the music that option brings.
- It goes to `reframework\stage_mods\<Mod name>\`; installing again updates it. The Installed page shows an **Extra stage** row whose **Uninstall** deletes it. A REFramework script that comes with the stage goes to `reframework\autorun` and leaves with it, unless you changed it; a script of the same name from another mod is kept as it is. A music option that only picks one of the game's songs goes in with the stage option you tick it with, so that stage plays it.
- If another mod replaces the same stage, the extra stage still looks like itself, with the game's own scene, props and music where it has none. Needs a newer Slotsloader than 1.47.1.4.
- Stage mods that come as a `.pak` are found by the library search "stage" too.

### Add to outfit
**Add to outfit** copies only the ticked options (a bundle's hair, for example) into an extra outfit the Manager installed. It replaces files with the same names, nothing else. Outfits on another slot than the files can't be picked. The Installed page shows what was added; **Added parts** reorders or removes them (the top one wins).

A fighter's VFX mod, such as new fireballs, fits too; VFX all fighters share need **Replace original**.

### Edit options
On the Installed page, select an outfit or a replacement and click **Options**. Every option of its mod is listed, the installed ones marked "installed"; tick others and click **Use these**. Undo puts the earlier ones back. Shift+click opens the Mod library instead. Two or more slots from one mod show as one row with "N slots"; click its arrow to see each slot.

### Load order
Select an extra outfit and click **Load order**. Drag the fighter's outfits into place and click **Save order**. It applies when SF6 starts next; close SF6 first. Outfits SF6 has not loaded yet get a slot after one start.

### Random list
**Random** on the Installed page sets what Random picks: **In order** or **Shuffled**, with repeats and the colours each outfit may wear (none ticked: any). Drag rows into order. **Random** keeps the usual draw. Costumes a game update adds show up here by themselves.

### World Tour masters
**World Tour** on the Installed page sets what each fighter's master wears in World Tour: one of the game's own outfits, owned or not, or one of your extra outfits. Outfit 1 stays the same everywhere else. It applies when SF6 starts next. Outfits made from Outfit 1 fit best; on others, small clothing details may move less. New extra outfits are listed after SF6 has started once.

### What other players see
Other players don't have your mods: online, an extra outfit looks to them like one of the game's outfits. Choose which on **Settings → Slotsloader**, under **Other players see your extra outfits as**. You must own it; for a fighter without it they see Outfit 1. **Random** draws one of those you own, and the number beside each outfit says how often it comes up (0× = never).

### Outfit recipes
A recipe writes down one outfit: its mod, its options and the parts added on top, in order. On the Installed page, the **Recipes** icon (or **Recipes** on an outfit) lists them: **Install as extra outfit** makes a new outfit from one, and **New recipe** opens the builder, filled with the selected outfit and its added parts. Searching "recipes" or "rc" finds outfits that match one.

### Save disk space

Slotsloader copies your extra outfits into its own costume pak, so their files take space twice. **Settings → Slotsloader → Save space: don't keep big textures twice** empties the big textures in `reframework\costume_mods` once they are in that pak. The outfits look the same in the game, and the pak is the same.

- Keep your mods in the Mod library. The Manager puts a texture back from the pak or from its mod whenever it is needed: when you turn an outfit off, save a preset, add parts, or delete its mod.
- An outfit with added parts, or whose mod is not in the library, keeps all its files.
- The space is freed at the next game start that builds the pak. Untick the box to put everything back. It needs a recent Slotsloader; a line under the box says so when yours is older. New Managers start with it ticked; others offer it once.
- **Turn outfit mods off** removes that pak, so the Manager puts every texture back first. This takes a moment and needs the full space on the game's drive.
- An older Slotsloader Manager doesn't know about emptied textures. `update-rollback` puts them back first and turns this off. Untick the box yourself before you go back in any other way.

### Play vanilla for a while
Settings → Game files & replacements → **Turn outfit mods off** switches replacements and extra outfits off. Tool mods stay on. The same button, or the banner, turns them back on.

### Organize a bundle
In the library, right-click a ZIP, RAR or 7Z with several options and choose **Reorder bundle**. Select an option to rename it or change its rule. Use **New group** under the selected item, then drag options onto it or use **Move under**. Drop an option near the top or bottom edge of a row to place it above or below that row. Pick **Choose one** for required alternatives or **Choose up to one** when the base outfit works on its own. The line under the list says when a rule would stop the layout from saving.

**Suggest layout** works locally. It groups recognizable alternatives and explains which rules came from the author. Review any uncertain groups before saving. Use **Undo suggestion** to return to the previous draft.

**Save ZIP** puts the layout in the ZIP's comment; its files stay as they are, so installed copies don't show "Source changed". **Save layout** (RAR, 7Z) keeps it in the `Data` folder and never changes the archive; a renamed or moved copy keeps it. **Restore author layout** lets you preview the original menu and save it again. An installed outfit uses its existing files until you reinstall it. If a saved layout no longer fits (files added in another program), the author's layout shows with a note; open **Reorder bundle** and save to replace it.

## Presets
> Save your setup as a list, and switch to it or add it later.

On the Installed page, click the **Presets** icon. Type a name, choose **Extra outfits**, **Replacements** or **Both**, and click **Save**. A preset saves everything of that kind that is on.

### What a preset holds
- A list, not copies: each mod's place in your libraries, its options, outfit name and order. Most presets take a few KB.
- Only mods that aren't in your libraries are copied into it: a manual drop, or a mod you deleted or moved outside the Manager. The preset marks each copy with its size.

### Switch or add
- **Switch to it** makes the preset what's on: its mods turn on or are installed, the others turn off. It first lists what changes. Nothing is uninstalled, and **Undo** brings back what was on, in the same order.
- **Add to what's on** only turns on or installs what is missing.

A switch touches only the kinds the preset holds. Other tool mods stay on unless you tick the box in the question; REFramework, Slotsloader and Native Core always stay, and so do outfits you dropped into the game folder or installed with **Install all variants**. **In use** marks the preset that is on now. Mods that can't come back are named, and the rest goes ahead. Close SF6 before changing replacements.

### Edit a preset
Click the **×** beside a mod to take it out, or use **Add mods**, **Update to what's on now** or **Rename**. Edits are saved at once, with **Undo**, and never change the game. On the Installed page, right-click the selected mods and choose **Add to preset**.

**Delete** removes a preset after one question. It can't be undone.

Presets live in `reframework\.slotsloader-installer-presets` in the game folder. Keep that folder if you move the game.

!! OLDER PRESETS: Presets saved before 1.0.8 are full copies and show "full copy" with their size. Save a new preset and delete the old one to free the space.

## Convert RAR and 7Z to ZIP
> Make RAR and 7Z mods open and preview as fast as ZIP mods.

RAR and 7Z mods are read through 7-Zip, so a large one is slow to show its preview and options. **Settings → General → Convert RAR to ZIP** turns them into ZIPs once.

### Before it starts
The first question says how many mods convert, the space they take, and what is left out. The ZIPs need about as much space again until you remove the originals. Nothing happens until you click **Convert**. Left out:
- Mods your external mod manager has installed (it knows its mods by file name). Uninstall it there first to convert it.
- A mod with a ZIP of the same name beside it. That ZIP is never replaced.
- A mod whose ZIP path would be too long (see [[A path is too long]]).

### While it converts
The window shows the mod, its number, a progress bar and the time left. Each mod gets a ZIP of the same name beside it, with the same files and folders, each checked against the original (size and CRC). The ZIP keeps the original's dates (the **Added** sort stays) and its saved bundle layout. **Cancel** stops after the mod being converted. A mod that needs a password, is damaged, or doesn't fit on the drive is skipped and listed with the reason.

Installed extra outfits and their added parts, replacements, Install all variants copies, recipes, presets, a typed name and the history all switch to the ZIP. Nothing needs reinstalling.

### The originals
**Move originals to Recycle Bin** asks once more, then moves the converted mods' RAR and 7Z files to the Recycle Bin, never deleting them for good. If you keep them, each mod shows twice in the Mod library.

## Updates
> How the Manager and Slotsloader stay up to date.

At start and once a day the Manager checks GitHub for a new Manager or approved Slotsloader. When there is one, a notice at the bottom right says what it brings, with **Update**, **What's new**, **Skip this version** and ✕. Nothing installs until you click **Update**.

- **Manager update:** downloads the release, checks its SHA-256, replaces the program files and restarts. Your settings and records in `Data` stay. The previous version is kept: with the Manager closed, run `& '.\Slotsloader Manager.exe' update-rollback` in PowerShell in its folder to put it back.
- **Slotsloader update:** offered for a Slotsloader the Manager installed. It goes through the health check and installs over the old one at the same priority. Close SF6 first. An approval taken back offers **Go back**; ✕ or **Skip this version** closes that offer until another version is approved.
- **Native Core update:** offered for a Native Core the Manager installed, when a newer one is approved.
- **Slotsloader installed outside the Manager:** **Install** in the notice lets the Manager's settings apply. With another mod manager, turn off its Slotsloader entry first.

**Settings → Slotsloader** has **Check automatically (daily)**, **Include test builds** (Manager pre-releases) and **Check now**, which also shows a version you skipped or a **Go back** offer you closed.

# When things go wrong

## Extra outfits don't show
> Work down this list. Most cases are a missing tool or a game that hasn't restarted.

### Check the Installed page first
Select the outfit. Its row says what Slotsloader did with it:

- "Restart SF6 to load" or "Start SF6 to load": Slotsloader builds outfits when SF6 starts. Close SF6 completely and start it again.
- "Loaded" with an outfit number: it is in the game. Look for that number on the character select screen.
- "Not loaded by Slotsloader": Slotsloader skipped it. Open `SF6_CostumeLoader.log` in the game folder. Lines starting with `WARN` or `ERROR` name the mod and the reason.
- "Disabled": select it and click **Enable outfit**.
- "Slotsloader result unreadable": start SF6 once more. If it stays, ask for help and share the log.

### Common causes
- REFramework is missing, out of date, or SF6 hasn't started with it yet. Under **INSTALL AS** (Extra outfit mode) a button installs or updates it, or a line says what to do: start SF6 once, or install or update REFramework in the external mod manager that installed it.
- Slotsloader isn't installed: a button under **INSTALL AS** installs it.
- You used **Gear → Restore → Remove this Manager's mods**. It also removes the REFramework and Slotsloader the Manager installed. **Undo** brings them back, but only while your external mod manager has no mods installed. Otherwise the button under **INSTALL AS** installs them again. See [[Restore and undo#Undo]].
- Slots built on Outfit 2, 3 or 4 only show if you own that outfit. Outfit 1 and Drive Tech (C5) slots always show.
- The wrong **CHARACTER** was picked. The Manager doesn't move a mod to another fighter.
- A variant is turned off. An archive you dropped into `costume_mods` with several variants has a **VARIANTS** list in its details on the Installed page.
- A fighter's outfits past the 100th are left out and named in the log.
- Mods of only colours or textures, with no model, give no outfit. They change an original one: use **Replace original**.
- "Textures missing": do what the Report says: tick an option, install its main mod, or install the mod again.
- "Parts don't fit together": tick an option the Report names, or uninstall the other mod of that outfit.

## Game won't start or a black screen
> Start with the smallest fix you can undo, and go further only if you need to.

### Step 1: remove this Manager's mods
**Gear → Restore → Remove this Manager's mods** takes out every replacement and tool mod the Manager installed and restores the original files. **Undo** in the status bar puts them all back. If SF6 starts now, press **Undo**, then on the Installed page **Disable** the replacements one at a time until you find the one that breaks it. Each Disable has its own Undo.

Keep the Manager open and make no other change before you press Undo: the Undo ends at your next change or when you close the Manager. While your external mod manager has mods installed, Undo waits ("Can't undo yet: …").

This also removes REFramework and Slotsloader if the Manager installed them, so extra outfits don't load until you press **Undo**.

### Usual suspects
- A PAK mod made for an older game version can stop SF6 from starting. Uninstalling it puts the game back.
- A **Leftover PAK** row on the Installed page: a patch PAK no mod manager lists, which SF6 still loads. See [[Leftover PAKs]].
- A **Leftover files** row: loose files in `natives` no mod manager lists. See [[Leftover files]].
- A missing number in the patch PAKs (`re_chunk_000.pak.patch_NNN.pak`) can stop the game at a black screen. The Manager fills such a gap with an empty placeholder at start-up and on refresh, while SF6 and the external mod manager are closed, and says so in the status line.
- If loading stalls on the character select screen, an extra outfit may be the cause. Select it on the Installed page and click **Report** to check its installed files and last Slotsloader result, or **Disable outfit** to test without it. Check `SF6_CostumeLoader.log` in the game folder for loader warnings.
- SF6 was just updated: see [[After an SF6 update]] first.

### Step 2: clean up the game files
**Gear → Restore → Clean up game files** gives a clean game folder and keeps your mods. See [[Clean up game files]]. If SF6 starts after it, turn your mods back on and check them one by one.

### Step 3: restore the game to vanilla
If it still won't start, **Gear → Restore → Restore game to vanilla** removes all mods (your external mod manager's too), every patch PAK and the `natives` folder. Extra outfits stay, and so do REFramework and Slotsloader if the Manager installed them. A REFramework or Slotsloader your external mod manager installed goes with its mods; install them again with the button under **INSTALL AS**. It has no Undo. See [[Restore and undo#Restore game to vanilla]].

### Step 4: verify the game files
If the Manager says some game entries "couldn't be proven", or the game still fails, verify SF6's files in Steam. Then **Reapply** your replacements.

## After an SF6 update
> Reapply your replacements when the game files change.

An SF6 update or a Steam file check puts the game's original files back, so your replacements stop showing in game. Extra outfits work differently: Slotsloader rebuilds its data from the game's own files at the next start.

### What you'll see
- The Installed page shows a banner: "Game files changed. Reapply your replacements", or "SF6 was updated after your replacements were applied. Run a health check on them."
- Every other page shows the same notice at the bottom right, with **Reapply**, **Show details** and ✕. ✕ hides it until something else changes.
- **Launch SF6** warns you first. Click it again within 15 seconds to start anyway.

### What to do
- Close SF6. While it runs, the notice says "Close SF6 to reapply your replacements…". With the PAK method, close your external mod manager too.
- Click **Reapply**. It copies your replacements back into the game files.
- Nothing is reapplied until you click.
- If a mod looks wrong after the update, open it in the Mod library with **Replace original**: the [[Replace original#The Report|health check]] runs again against the new game files.

### Other notices
- "N game entries left invalidated by another tool" with **Repair**: game entries that no installed mod owns were left invalidated. **Repair** restores the ones it can prove. For the rest, verify SF6's files in Steam.
- Character swaps broken by the update: reinstall the affected mod to apply [[Automatic fixes#Character-swap repair|character-swap repair]].
- The game won't start after the update: see [[Game won't start or a black screen]].

## Replace original is off
> Why the Manager won't replace files right now, and how to turn it back on.

### Your external mod manager has mods installed
A banner across the top says **Replace original is off** while it has mods installed, with **Migrate mods here**; the footer says it too. The Report adds "…so only Extra outfit, Slotsloader, Native Core and REFramework install here."

This keeps two managers from changing the same game files. While it lasts:

- Extra outfits, Slotsloader and REFramework still install. REFramework that your mod manager installed is updated there.
- Replace original, PAK mods and other tool mods wait. So do enabling, moving and **Reapply**.
- Disabling, uninstalling and **Remove this Manager's mods** still work for the Manager's own mods, but the Undo of Remove this Manager's mods waits until that manager's list is empty.

To turn it back on, uninstall every mod in your external mod manager. The Manager doesn't uninstall them one by one (only **Restore game to vanilla** removes them all). Once that manager's list is empty, Replace original comes back on its own. If a mod still shows in game afterwards, see [[Leftover PAKs]]. Or move them here: [[Using it with your mod manager#Moving everything to the Manager|Moving everything to the Manager]].

### Your external mod manager is open
The header shows "● Mod manager running". While your replacements use the PAK method, PAK installs and every change on the Installed page wait: "Close the external mod manager first: with the PAK method, both apps edit the same PAK." Extra outfits, loose-file replacements and new tool-mod installs go ahead. Close it and try again.

### SF6 is running
The header shows "● Game running". In Replace original mode the footer says "Close SF6 to install": replacements and tool mods wait until SF6 is closed, except loose-file changes to the `natives` folder. Extra outfits and variant choices can change while it runs; they load at the next start.

## Leftover PAKs
> Patch PAKs that no mod manager lists, and how to remove them safely.

A patch PAK is a file named `re_chunk_000.pak.patch_NNN.pak` in the game folder, and SF6 loads every one of them. Sometimes one stays behind after you uninstall everything in your external mod manager, so the "uninstalled" mod still shows in game.

### How to spot one
The Installed page lists each one as **Leftover PAK**, with "not listed by any mod manager", its size and its file name. Leftover rows stay at the top of the list, under every filter and sort.

### Remove it
- Close SF6 and your external mod manager.
- Select the row and click **Remove PAK**. There is no question: the click is enough.
- The status says "✓ Removed leftover PAK …" with **Undo**.
- If a higher-numbered patch PAK exists, an empty placeholder keeps the removed PAK's number, so the PAKs after it still load. Other PAKs are never renumbered.

### Undo
**Undo** puts the PAK back while its number is still free or held by the placeholder. If another PAK has taken the number meanwhile, it can't go back. When the Undo ends unused (your next change, or closing the Manager), the removed PAK goes to the Recycle Bin. If the Recycle Bin can't take it (a drive without one, or a file too big for it), it is deleted.

!! CHECK FIRST: A PAK you copied into the game folder by hand looks exactly the same. Nothing is removed without your click, so remove only PAKs you don't want.

Leftover PAKs are only looked for when the Manager finds your external mod manager, through its `Mods` folder in your **Mod libraries**. If it isn't found, or its list can't be read, nothing counts as leftover.

## Leftover files
> Loose files in the game's natives folder that no mod manager lists, and how to remove them.

Files in the game's `natives` folder that neither this Manager nor your external mod manager lists: left behind when an uninstall there missed some, or added by hand. SF6 reads such a file where another tool turned off the game's own copy, and Slotsloader outside Manager mode shows them as outfits of a mod named natives.

The Installed page shows them all as one **Leftover files** row at the top of the list, with how many there are, their size and their folders.

- Close SF6 and your external mod manager, select the row and click **Remove files**. The status offers **Undo**; when the Undo ends, the files go to the Recycle Bin.
- A file that may stand in for a game file another tool turned off stays until **Repair** on the banner restores that game entry. Removing it first would leave SF6 without the file.
- Files you added by hand look the same, so remove them only if you don't want them. Like leftover PAKs, they are only looked for when the Manager finds your external mod manager.

To clear every patch PAK and the whole `natives` folder at once, use [[Clean up game files]].

## Clean up game files
> A clean game folder that keeps your mods: they come back with one click.

**Gear → Restore → Clean up game files**, with SF6 and your external mod manager closed:
1. Your outfit mods are turned off, as **Turn outfit mods off** does, and so are tool mods with files in `natives`.
2. Game entries another tool left invalidated are put back.
3. Every patch PAK (`re_chunk_000.pak.patch_NNN.pak`) and the `natives` folder go to the Recycle Bin, Slotsloader's own PAKs too: it builds them again when SF6 starts with your mods on.

The game's `re_chunk_000.pak` and the `dlc` and `pdlc` folders stay, and so do REFramework, your extra outfits and your library. A linked folder inside `natives` stays too, and what it points to is not touched. One question first lists what goes. If the Recycle Bin can't take the files, it says they are deleted for good.

Afterwards click **Turn mods back on** on the banner: your mods are installed again and Slotsloader rebuilds its PAKs at the next start. A PAK mod whose patch number another PAK took meanwhile moves to the next free number.

It won't start while your external mod manager still lists mods (uninstall them there first; their files are in the same places), while a migration from another mod manager is in progress, or while a game entry is invalidated and nothing proves its value (verify SF6's files in Steam first).

## RAR or 7Z mods won't open
> How the Manager finds 7-Zip, and what to do when an archive won't read.

ZIP files and folders work without 7-Zip. RAR and 7Z archives are read with 7-Zip. When none is installed, the Mod library shows an **Install 7-Zip** button: one click downloads the Manager's own copy into its `7-Zip` folder. **Install dependencies** in Settings takes it along too, or install 7-Zip yourself.

### Which 7-Zip is used
**Settings → General → 7-Zip (RAR and 7Z)** can stay empty ("Automatic"). Rest the mouse on its caption to see which 7-Zip runs; a line shows under it only when none can be used:

- A path you chose yourself always comes first.
- Then 7-Zip installed with its installer, found through its registry entry or `Program Files\7-Zip` ("Using your installed 7-Zip"). Choose a portable copy in Settings.
- An installed 7-Zip older than the Manager's copy gives way to it, because 7-Zip before 15.06 can't open RAR5 archives.
- Otherwise the Manager's own copy ("Using the Manager's own 7-Zip").

### Error messages
- "RAR and 7Z mods need 7-Zip, and none is installed…": click **Install 7-Zip** in the Mod library. When the download fails, the message says why: check your connection and click again, or install 7-Zip yourself.
- "Not found at that path · clear the field to find 7-Zip automatically": the path in Settings is wrong. Clear the field.
- "Compressed ZIP data is corrupt…" or a size mismatch: the download is damaged. Download the mod again.

### Other cases
- An archive that needs a password can't be opened. Extract it yourself and put the folder in one of your mod libraries.
- While the library is being read, a row shows **Reading…**. Search `is:unreadable` to list the mods the Manager couldn't read.
- RAR and 7Z mods open slowly: convert them once with [[Convert RAR and 7Z to ZIP]].

## A path is too long
> Windows limits file paths to 259 characters until long paths are turned on.

A mod with deep folders, in a game folder that is deep too, can need a longer path while it installs: the Manager unpacks RAR and 7Z files next to the game, keeping the mod's own folder names. Windows refuses such a path unless long paths are turned on for the whole PC. The Manager is already set up to use them; Windows only needs the switch.

The install then stops before anything changes, with "This path is too long for Windows (… characters; the limit is 259 while Windows long paths are off)" and the path.

### Turn on long paths
- Windows 11: **Settings → System → Advanced → Enable long paths**.
- Or, in Command Prompt or PowerShell opened as administrator: `reg add HKLM\SYSTEM\CurrentControlSet\Control\FileSystem /v LongPathsEnabled /t REG_DWORD /d 1 /f`
- Close the Manager and open it again, then install again.

### Without long paths
- Shorten the mod's folder names: extract the archive, rename its long folders (keep the `natives` folders as they are) and put the folder in one of your mod libraries.
- A game in a shorter folder helps too, like a Steam library at the top of a drive instead of under `Program Files (x86)`.

## Restore and undo
> What each undo and restore option does, from the lightest to the full reset.

### Undo
Many actions happen at once and show **Undo** in the status bar: **Disable** and **Enable** of a replacement or tool mod, **Move up** and **Move down**, **Remove this Manager's mods**, changing the replacement method, turning the loose file loader on or off, **Remove PAK**, and turning a variant on or off. An Undo lasts until your next change or you close the Manager. If it can't run yet, it says why and stays.

**Uninstall has no Undo.** It keeps no copy, so reinstall the mod from the Mod library. An outfit or replacement with no library source (a manual drop) goes to the Recycle Bin instead. If the Recycle Bin can't take it, an outfit stays installed and a replacement's files are deleted; the status line says which. Deleting a mod in the Mod library also moves it to the Recycle Bin.

### Remove this Manager's mods
**Gear → Restore → Remove this Manager's mods** removes every replacement and tool mod the Manager installed and restores the original files. That includes REFramework and Slotsloader if the Manager installed them, so extra outfits stop loading until you press **Undo**, which puts everything back. Undo waits while your external mod manager has mods installed and ends at your next change, so your enabled replacements are saved as a preset first. Your extra outfits and your external mod manager's mods are not touched. The same action is **Restore original game files** on the Installed page banner and in **Settings → Game files & replacements**.

### Restore game to vanilla
**Gear → Restore → Restore game to vanilla** asks first and has no Undo. Close SF6 and your external mod manager first. It removes:

- every mod this Manager installed, except its REFramework, Slotsloader and Native Core;
- every mod your external mod manager installed (its list is cleared);
- all patch PAKs (`re_chunk_000.pak.patch_NNN.pak`) and the `natives` folder.

It then puts back the game entries mods invalidated. Your extra outfits stay, and your mods stay in your libraries to reinstall. A REFramework or Slotsloader your external mod manager installed is removed with its mods, so extra outfits need them installed again.

!! NO UNDO: Restore game to vanilla can't be undone. Try [[Restore and undo#Remove this Manager's mods|Remove this Manager's mods]] first.

### When another tool changed a file
If another tool replaced or deleted a file the Manager installed, uninstalling or restoring asks "Game files changed by another tool". **Restore original** brings the game's file back, **Keep current file** leaves the other tool's file, and **Cancel** changes nothing.

A tool mod's own data is not part of this. Files a mod ships under `reframework/data` are that mod's settings and saved data, and the mod may rewrite them while SF6 runs. The Manager leaves them as the mod wrote them: no notice, and **Reapply** keeps them. Uninstalling or disabling the mod removes them with it. A missing one is still put back by **Reapply**.

For any other changed file of a tool mod that you want to stay as it is (a script you edited, for example), click **Keep changes** on the "Game files changed" notice. The Manager then leaves that file alone: no notice, and **Reapply** keeps it. It is still the mod's file, so uninstalling or disabling the mod removes it, and an update that ships a new version of it replaces it. **Undo** reports it again. **Keep changes** is not offered for replaced game files (`natives`) or for Slotsloader's files: there, a change means another tool took the file, and **Reapply** or uninstalling decides.

# Reference

## Files and folders
> Where the Manager keeps its data, and what it puts in the game folder.

### The Manager's folder
- `Slotsloader Manager.exe`, with its `.exe.config` beside it, and `README.md`.
- `7-Zip`: the 7-Zip copy used for RAR and 7Z archives.
- `Slotsloader`: the Slotsloader build the Manager installs, so installing it works offline.
- `Data`: your settings and records (below). Keep it when you update.

You can move or rename the whole folder, `Data` included, while the Manager is closed. Never move `Data` on its own.

### The Data folder
Open it with **Settings → General → Open Data folder**.

- `settings.json` (game folder, 7-Zip, mod libraries), `view-settings.json` (window and filter choices) and `replace-settings.json` (replacement settings).
- `log.txt`: the Manager's log. Share it when you ask for help.
- `history.jsonl`: the timeline on the History page.
- `replace-state.json` and `replace-store`: your installed replacements and their stored copies. The store can be moved in **Settings → Game files & replacements**.
- `replace-backups` and `pak-backups`: the original game files and PAK tables that uninstall puts back.
- `downloads`, `leftover-paks`, `leftover-files`, `pak-repairs`, `portraits` and `updates`: downloads, removed leftover PAKs and files kept for Undo, repair records, fighter portraits and the previous version after an update.

### In the game folder
- `reframework\costume_mods\<Character>\<Outfit name>`: extra outfits. Disabled ones wait in `reframework\.slotsloader-installer-disabled`.
- `reframework\.slotsloader-installer-presets`: your presets.
- `reframework\data\SF6_Costumes_Data`: Slotsloader's data, including `outfits.json`, `variants.json` and `variant_choices.json`.
- `natives`: loose replaced files.
- `re_chunk_000.pak.patch_NNN.pak`: patch PAKs from PAK mods, Slotsloader's outfit PAK and other tools. SF6 reads them in number order and stops at the first missing number.
- `dinput8.dll` (REFramework) and `amd_ags_x64.dll` (Slotsloader). The files they replace are backed up and put back on uninstall.
- `SF6_CostumeLoader.log`: Slotsloader's log.

## Command line
> Check and manage mods without opening the window.

`Slotsloader CLI.exe` is not in the download: build it from the source on GitHub (`build.ps1`) and put it beside the Manager. It uses the same `Data` folder, settings and safety checks. Run it from PowerShell in the Manager's folder, for example `& '.\Slotsloader CLI.exe' replace-status`. The full guide is `docs/CLI.md` in the source.

### Useful commands
- `list-options <mod>`: the mod's option IDs, defaults and file counts.
- `test-mod <mod>`: checks a mod's selection without installing anything. Without `--select` it uses the mod's default options; pick a bundle's options with `--select <ID>`.
- `replace-status`: game files, installed replacements, patch PAKs (leftovers included) and any problems. It changes nothing.
- `replace-plan <mod>`: the Replace original health check.
- `replace-install <mod>` and `replace-uninstall <name>`: install or uninstall a replacement.
- `replace-reapply`: the same as **Reapply** after an SF6 update.
- `replace-restore-all --yes`: the same as **Remove this Manager's mods**, but with no Undo.
- `replace-vanilla --yes`: the same as [[Restore and undo#Restore game to vanilla|Restore game to vanilla]].
- `pak-repair`: lists game entries left invalidated by another tool; add `--yes` to repair the proven ones.
- `variants`: lists the variants of archives you dropped into `costume_mods`; `--set` turns one on or off.
- `update-check` and `update-rollback`: check for updates, or go back to the version before the last update.

`--game <folder>` picks the game folder; without it the one in Settings is used. Exit code 0 means success, 1 refused or failed (the reason is printed), 2 invalid arguments.

## Getting help
> Where to ask, and what to send so someone can help quickly.

### Ask on Discord
**Settings → About → Discord** (under **Community & support**) opens the invite. The Discord icon at the right end of the status bar does the same. The **Source code** card leads to the GitHub page, where you can report issues.

### What to share
- What you did, what you expected, and the mod's download link.
- The Manager's log, `Data\log.txt` (**Settings → General → Open Data folder**).
- For extra outfits, Slotsloader's log: `SF6_CostumeLoader.log` in the game folder. Lines starting with `WARN` or `ERROR`, and the `check:` lines, show what it found and repaired.
- For a replacement, the Report (click **Report**) or a screenshot of it.
- For a banner on the Installed page, click its text to see every detail. Ctrl+C copies them.

Before you post, remove anything personal from paths, such as your Windows user name.
