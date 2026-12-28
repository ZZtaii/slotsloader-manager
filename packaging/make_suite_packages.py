"""Build the Fluffy packages of a release (build.bat first):

  SF6_NativeCore_<core version>.zip    reframework/plugins/sf6core_native.dll
  SF6_SlotsLoader_<version>.zip        make_fluffy_package.py (works with or without the core), with report_mod.dll, Report a bug,
                                       which does nothing without the core: its texts and a config.json with the Worker's address alone
  SF6_ColorMod_<color mod version>.zip reframework/plugins/SF6_ColorModNative.dll + its locale table (needs the core)
  SF6_CRSM_<recording manager version>.zip  the SF6 Recording Manager: reframework/plugins/SF6_CRSMNative.dll, its locale
                                       table, settings.json (every owner native, standalone auto) and the Community
                                       config.json (needs the core)
  SF6_ProfileMod_<version>.zip         reframework/plugins/profile_mod.dll (needs the core)
  SF6_CustomCombos_<version>.zip       reframework/plugins/SF6_CustomCombos.dll and the tables it reads, under
                                       reframework/data/SF6_CustomTrials_data/ (needs the core 0.9.14: its GUID texts)
  SF6_TrainingLab_<version>.zip        reframework/plugins/SF6_TrainingLab.dll alone, no config (the DLL makes
                                       reframework/data/SF6_TrainingLab/config.json; needs the core 0.9.47: pm_game_row, X on a row, the framed window's rows, the picker borrow, pm_pick_tabs, pm_child_x, pm_pick_focus, pm_shortcut, pm_notice)

Custom Combos ships the fighters' tables the DLL reads to name and judge the moves, from the tracked
custom_combos/data/SF6_CustomTrials_data/ (_labels/<Fighter>.json, _actions/<Fighter>.json, _end_delays.json), and the
trials of that folder (<Fighter>/<name>.json): only imports the GAME validated (its judge passed every step of the trial's
own example; they are put there by the owner's private tool from the verdicts, never by hand), see cc_trial_check.
Checked, the build stops: any other file there (a recording, config.json, an editor or lab file), a fighter of cc_trials.hpp's
kFighters without both tables or a table for no fighter, a table that is no JSON object or names another fighter_id, an
absolute path, a user folder or an address in one, a key the DLL never reads (CC_KEYS: the game's own move names that
the label tables carried in "en" / "fr" never ship, a skill keeps "cmd" and "m"); the core of the release older than
CC_MIN_CORE. The DLL creates the rest
itself (config.json, _rec_settings.json, the fighters' folders, _trash). The tables are written with LF line ends, as the
repository stores them, whatever the checkout did to them.

The core, Color Mod, Recording Manager, Profile Mod, Custom Combos and Training Lab versions are read from their sources. No game path is shared by two
packages: the core is its own package, so every mod that needs it uses the same one.

The Recording Manager's config.json holds the Community Worker's address and its API key. It never goes into git: it
is read from crsm/package/config.json, a local file git ignores (copy crsm/package/config.example.json and fill it).
Checked, the build stops on the first broken rule: the config present, untracked, ignored, not the template, an https
api_base; the key in no packaged file but that config.json (the DLL included); no identity.json (a player's Community
token), no reframework/autorun/ (no Lua), no SF6_CommunityBridge.dll, no SF6_NativeLocale_data/ path; the DLL newer
than every crsm/src file and holding its version string. --without-crsm skips that package, --without-report takes
report_mod.dll out of the Slots Loader's (a clone without the config needs both).

The Worker's address holds a private name: it is in no tracked file. report_mod's config.json gets it from the same local
crsm/package/config.json. Checked on every zip: the key only in the Recording Manager's config.json, the address only there
and in report_mod's, which holds the address and nothing else; no identity.json.

No DLL older than one of its sources goes into a package: each one is checked before the first zip is written.

Usage: python make_suite_packages.py --version <Slots Loader version> [--game "<game folder>"] [--out "<folder>"]
                                     [--without-crsm] [--without-report]
"""
import argparse, hashlib, json, os, re, subprocess, sys, zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
CRLF = chr(13) + chr(10)
sys.path.insert(0, HERE)
from make_fluffy_package import CHARACTERS      # the 32 character folders of costume_mods, reused for color_mods
CRSM = os.path.join(REPO, "crsm")
CRSM_MIN_CORE = "0.9.5"       # 0.9.5: on_confirm (Confirm on spin rows, the drill details dialog); 0.8.0: the Native Core's training pause-menu service (pm_*), needed by the Recording Manager
PROFILE_MIN_CORE = "0.8.2"   # ui_clone_control / ui_agents / ui_find_cached, as the Slots Loader's Replays tab
CC_MIN_CORE = "0.9.14"       # text_new / text_set / obj_set_guid (GUID texts): Custom Combos stays off without them
CC = os.path.join(REPO, "custom_combos")
CC_DATA_REL = "custom_combos/data/SF6_CustomTrials_data"
G_CC_DATA = "reframework/data/SF6_CustomTrials_data"
TL_MIN_CORE = "0.9.61"       # 0.9.61: a section button's own window (pm_child_closes: the Advanced Training section, Hit Confirm's window with Start / Stop / Back, tested in game for 1.6.0; an older core: no Advanced Training section, probed with SF6CORE_HAS); 0.9.52: the section Footsies Settings (pm_tab, its button row, the in-place slot lists, pm_hud_play), the pair tested in game for 1.5.2 (an older core: Footsies falls back to a row of Screen Display Settings with its window, probed with SF6CORE_HAS, not run in game); 0.9.49: the game's slot rows (pm_child_slot), choices between arrows (pm_child_labels) and a slot's own window (the Footsies window); 0.9.48: 20 rows in the framed window and sliders below 0 (the Footsies window); 0.9.47: a row in the game's Shortcut Settings for every shortcut (four with 1.4.6; the game's menu has 20 rows); 0.9.46: pm_shortcut / pm_notice (the Distance Zone and Place at Range rows of the game's Shortcut Settings, their message); 0.9.45: pm_child_x (X on a zone row of the Distance Zones window: Place at Range, the pause menu closes); 0.9.44: pm_pick_tabs (the borrowed move picker shows only the tabs that hold a pickable move) and the picker's entry transition; 0.9.43: X on a client row (on_x), child rows in the game's framed window (pm_child_row / pm_child_open), the game's move picker borrowed (pm_pick_open / pm_pick_borrowed) for the Distance Zones menu;
                             # 0.9.38: pm_game_row (the Display rows); 0.8.2: ui_clone_control and ui_set_* for the boxes themselves
TL = os.path.join(REPO, "traininglab")
G_TL_DLL = "reframework/plugins/SF6_TrainingLab.dll"
CRSM_OWNERS = ("community", "files", "replay", "reversal", "record", "ui")
CRSM_CONFIG_REL = "crsm/package/config.json"
G_CRSM_CONFIG = "reframework/data/SF6_Community_data/config.json"
G_REPORT_CONFIG = "reframework/data/SF6_ReportMod_data/config.json"
CRSM_FORBIDDEN = [
    (lambda p: p.lower().endswith("sf6_communitybridge.dll"), "SF6_CommunityBridge.dll (the v1.x bridge, replaced by the DLL's WinHTTP)"),
    (lambda p: p.lower().startswith("reframework/data/sf6_nativelocale_data/"), "the Color Mod's locale path (SF6_NativeLocale_data)"),
    (lambda p: p.lower().startswith("reframework/autorun/"), "a Lua script (the package ships the DLL alone)"),
    (lambda p: p.lower().endswith("identity.json"), "identity.json (a player's Community token: never in a package)"),
]

CODE = (".cpp", ".hpp", ".h", ".c", ".cc", ".inc")
HEADERS = (".hpp", ".h", ".inc")

def check_fresh(label, rel_dll, sources, version=None):
    """A DLL older than one of its sources never goes into a zip (the stale DLL of 1.23.0). sources: (a folder or a file, relative to the repo; the extensions looked at in a folder)."""
    dll = os.path.join(REPO, *rel_dll.split("/"))
    if not os.path.exists(dll):
        sys.exit("%s: missing %s: run build.bat first" % (label, rel_dll))
    t = os.path.getmtime(dll)
    for rel, exts in sources:
        top = os.path.join(REPO, *rel.split("/"))
        if os.path.isfile(top):
            walk = [(os.path.dirname(top), [], [os.path.basename(top)])]
        elif os.path.isdir(top):
            walk = os.walk(top)
        else:
            sys.exit("%s: the source %s is gone: update this list" % (label, rel))
        for root, _, names in walk:
            for n in names:
                p = os.path.join(root, n)
                if (os.path.isfile(top) or n.lower().endswith(exts)) and os.path.getmtime(p) > t:
                    sys.exit("%s: %s is older than %s: run build.bat first" % (label, rel_dll, os.path.relpath(p, REPO)))
    if version and version.encode("ascii") not in open(dll, "rb").read():
        sys.exit("%s: %s does not hold the version string %s: run build.bat first" % (label, rel_dll, version))

def local_config():
    """(key, Worker's host) of the local config, as bytes; (None, None) without it (the release checks then have nothing to look for)."""
    path = os.path.join(REPO, *CRSM_CONFIG_REL.split("/"))
    if not os.path.exists(path):
        return None, None
    cfg = json.loads(open(path, "rb").read().decode("utf-8-sig"))
    base = cfg.get("api_base") or ""
    host = base.split("://", 1)[-1].split("/", 1)[0]
    return (cfg.get("api_key") or "").encode("utf-8") or None, host.encode("utf-8") or None

def check_private(zips, with_report):
    """Every zip: the key only in the Recording Manager's config.json; the Worker's address only there and in report_mod's; report_mod's holds that and nothing else. Nothing of it is printed."""
    key, host = local_config()
    for zp in zips:
        name = os.path.basename(zp)
        with zipfile.ZipFile(zp) as z:
            for n in z.namelist():
                if n.endswith("/"):
                    continue
                if n.lower().endswith("identity.json"):
                    sys.exit("%s: %s: a player's token, never in a package" % (name, n))
                data = z.read(n)
                if key and key in data and not (n == G_CRSM_CONFIG and name.startswith("SF6_CRSM_")):
                    sys.exit("%s: %s holds the API key" % (name, n))
                if host and host in data and n not in (G_CRSM_CONFIG, G_REPORT_CONFIG):
                    sys.exit("%s: %s holds the Worker's address" % (name, n))
            has = G_REPORT_CONFIG in z.namelist()
            if has and not name.startswith("SF6_SlotsLoader_"):
                sys.exit("%s: report_mod's config.json belongs to the Slots Loader's package" % name)
            if name.startswith("SF6_SlotsLoader_"):
                dll = "reframework/plugins/report_mod.dll" in z.namelist()
                if dll != with_report or has != with_report:
                    sys.exit("%s: report_mod.dll and its config.json: expected %s" % (name, "both" if with_report else "neither"))
                if has:
                    cfg = json.loads(z.read(G_REPORT_CONFIG).decode("utf-8"))
                    if list(cfg) != ["api_base"] or not (host and host in cfg["api_base"].encode("utf-8")):
                        sys.exit("%s: report_mod's config.json must hold the Worker's address and nothing else" % name)

def sha(p):
    h = hashlib.sha256()
    with open(p, "rb") as f:
        for c in iter(lambda: f.read(1 << 20), b""): h.update(c)
    return h.hexdigest()[:16]

def version_in(path, pattern):
    m = re.search(pattern, open(path, encoding="utf-8").read())
    if not m: sys.exit("version not found in " + path)
    return m.group(1)

CORE_README = CRLF.join([
    "SF6 Native Core v%s",
    "===================",
    "",
    "The shared native-UI core of the SF6 mods of this release: reframework/plugins/sf6core_native.dll.",
    "Install it once; the mods that need it (SF6 Color Mod, SF6 Recording Manager) register with it at startup. On its own it",
    "changes nothing in the game, except that it makes sure Windows gives the game the 1 ms timer its 60 fps limiter needs",
    "(Windows 11 sometimes ignored the game's request: sessions stuck at 45 fps); it checks this every second and asks",
    "again when needed. An empty reframework/data/sf6core/timer_off.txt turns this off.",
    "",
    "AFTER A CRASH: reframework/data/sf6core/SF6_CrashReport.bat (double-click it BEFORE starting the game again) gathers",
    "the crash files into one zip and offers to send the report to the mods' team. Nothing is sent before you say yes.",
    "",
    "It also adds the OVERDRIVE EDITION line under the logo of the title screen. Its position and size are in",
    "reframework/data/sf6core/title.ini, made at the first launch and read when the game starts (pos_x and pos_y from 0 to 1, font_size).",
    "",
    "INSTALL: Fluffy Mod Manager (install this zip as a mod), or copy reframework/ into the game folder.",
    "REQUIREMENTS: REFramework in dinput8.dll, official build 1.5.8 or newer (plugin API 1.10).",
    "LOG: reframework/data/sf6core/sf6core.log",
    "UPDATES: once per launch the game asks GitHub (github.com) whether a newer SF6 Mod Suite release exists (nothing about",
    "you is sent) and, if so, offers it at the main menu. \"check_for_updates\": false in",
    "reframework/data/SF6_Update_data/state.json turns this off.",
    "",
])

COLORMOD_README = CRLF.join([
    "SF6 Color Mod v%s",
    "==================",
    "",
    "Extra costume colours, a colour editor (Fighter Settings > Edit Character, F on the Color row) and",
    "Drive colours per character and per player (character select and Training popup: X).",
    "Copy / paste a whole colour: on the editor's main page, C (pad X) copies every part of the colour, V (pad Y) pastes it",
    "onto the colour being edited, on any outfit of any character (the parts both have).",
    "With the SF6 Slots Loader 1.26 or newer, every Color row ends with Random (a colour drawn at each battle).",
    "",
    "REQUIRES the SF6 Native Core package (%s or newer) from the same release.",
    "Without it the mod stays inert; REFramework's log says: [ColorModNative] sf6core_native.dll not loaded: inert",
    "",
    "UPDATES: once per launch the game asks GitHub (github.com) whether a newer SF6 Mod Suite release exists (nothing about",
    "you is sent) and, if so, offers it at the main menu. \"check_for_updates\": false in",
    "reframework/data/SF6_Update_data/state.json turns this off.",
    "",
    "INSTALL: Fluffy Mod Manager (install this zip as a mod), or copy reframework/ into the game folder.",
    "REQUIREMENTS: REFramework in dinput8.dll, official build 1.5.8 or newer (plugin API 1.10).",
    "",
])

PROFILE_README = CRLF.join([
    "SF6 Profile Mod v%s",
    "===================",
    "",
    "Opens the full Fighter Profile where the game opens the limited one, using only what the server already sent: the",
    "sections it does not send stay empty. This does not bypass anyone's privacy settings.",
    "",
    "Steam name: R / pad X on a profile whose platform line already shows a Steam ID switches that line between the ID and",
    "the player's Steam name. Nothing changes when the profile opens. A line the game hides stays hidden. Only on a press,",
    "that ID is sent to steamcommunity.com to read the public name (a second request for an account with no community",
    "profile). Names are kept in memory for the session, never written to disk or to the log. On tabs where the game uses",
    "that key itself, the mod does nothing.",
    "",
    "Zen Mode (since 1.1.0): hides ranks (icons, gauges, rank-up notices), League Points and Master Rate, win streaks,",
    "player names, titles and clubs, and player details (country flags, platform icons, control types), to play with a",
    "clear mind: in matches, on the versus and result screens, in the menus, profiles, rankings, custom rooms and replays.",
    "Battle Settings has a new tab, Zen Mode: the first row turns it On / Off (Off when installed), five rows choose",
    "Hidden / Shown for each group. A change applies at once and is kept in reframework/data/zen_mode.json. It only",
    "changes what your own game draws: nothing is sent, nothing changes for the other player. During the fight itself",
    "it does no work on the game's thread: the fight's HUD is looked at around it only (a round's start and end, a pause).",
    "Zen Mode NEEDS A REFRAMEWORK NIGHTLY BUILD (plugin API 1.14 or newer; the stable 1.5.9.1 has 1.10). With an older",
    "REFramework the tab does not appear, REFramework's log says \"Zen Mode off\", and the rest of this mod works.",
    "If you used the ZenMode.lua script: its settings are taken at the first start (Zen Mode then starts On); remove",
    "reframework/autorun/ZenMode.lua, the two together do the same work twice.",
    "",
    "Battle Hub Player List (since 1.2.0): each player's Master Rate after the character icon, or their League Points when",
    "they have no MR; nothing for a player not ranked yet. The values come with the list the server already sends (no",
    "request), for the player's favourite character, the one whose icon the row shows. A long name scrolls in its place.",
    "The list's SORT menu has a MR row (high to low or low to high), and the list opens on the sort you chose last, also",
    "after a restart (kept in reframework/data/profile_mod_hub.txt).",
    "",
    "Battle Hub name plates (since 1.3.0): in the Battle Hub, each player's MR, or their LP when they have no MR, above",
    "their name, kept up to date while you are in the hub; nothing for a player not ranked yet. The values come from the",
    "Player List's answer. WHILE YOU ARE IN A BATTLE HUB, THE MOD ASKS THE GAME'S SERVER FOR THE HUB'S PLAYER LIST (the",
    "game's own request, the same the Player List makes) about once when you enter the hub, then at most once every 45",
    "seconds while a shown player's rating is not known yet; never during a match, never while the list is open. To turn",
    "these requests off, put hub_plate_refresh=0 in profile_mod.ini: the plates then fill only when you open the Player",
    "List yourself. Zen Mode's League Points / MR row hides the plates' line and the Player List column.",
    "",
    "Battle Hub connection icon (since 1.4.0): on each player's name plate in the Battle Hub, right of the name, the game's",
    "own antenna icon, as on a cabinet's card: wired or wifi, and the bars the game itself gives that player's connection.",
    "It only reads what the game already holds (nothing is sent) and shows nothing for a player the game has no measure for",
    "yet. Zen Mode's player details row (its Platform icon part) hides it.",
    "",
    "Zen breathing (since 1.5.0): Battle Settings > Zen Mode has a second tab, Breathing: a guided cardiac coherence exercise",
    "(1 to 5 minutes) on a calm full-screen page, a chime at each breath in and out, the game's music muted; an optional",
    "matchmaking lock until it ends; Skip Intro. \"Offer after sets played\" (Off, 1 to 10) and \"Offer after lost sets\"",
    "(Off, 1 to 5): after that many Ranked sets the second end-of-set menu shows one row, Start breathing exercise; the",
    "exercise then runs over the result screen and the menu comes back. Options > Audio > Detailed Sound Effects Volume",
    "Settings has a Chimes Volume row (0 silences the chimes). The page's picture (reframework/data/SF6_SuitePictures) is",
    "loaded by the SF6 Slots Loader 1.32.0 or newer; without it the game's own box is shown instead. Settings are kept in",
    "reframework/data/zen_mode.json.",
    "",
    "Force Replay Watching (since 1.6.0): with the SF6 Slots Loader 1.34.0 or newer, Replays > Settings > Force Replay",
    "Watching (Off, After every set, After every lost set): at the end of a Ranked set the second end-of-set menu shows Watch",
    "Replay alone and the set's first game plays. When the breathing exercise is due too, it comes first.",
    "",
    "Switches (reframework/data/profile_mod.ini, read at start; the file is not shipped, create it to use them):",
    "  full_profile=0   keeps the game's limited profile",
    "  steam_name=0     no Steam name key, no request",
    "  hub_rating=0     no MR / LP in the Battle Hub Player List, no MR sort, the sort not kept",
    "  hub_plate=0      no MR / LP above the name plates in the Battle Hub (1 by default)",
    "  hub_plate_refresh=0   the plates send no Player List request, they wait for the list you open (1 by default)",
    "  hub_plate_dx / hub_plate_dy   shift the plates' line (-200 to 200, 0 by default), read each time the plates appear",
    "  hub_plate_conn=0 no connection icon on the name plates (1 by default)",
    "  hub_plate_conn_dx / hub_plate_conn_dy   shift the connection icon (-200 to 200, 0 by default)",
    "  hub_plate_conn_scale   the connection icon's size (0.25 to 4, 1.05 by default: the size of the plate's own icons)",
    "  zen_breath=0     no Breathing tab, no offer, no Chimes Volume row (1 by default)",
    "",
    "REQUIRES the SF6 Native Core package (%s or newer) from the same release. Without it the mod does nothing",
    "(REFramework's log says: profile_mod: off).",
    "",
    "UPDATES: once per launch the game asks GitHub (github.com) whether a newer SF6 Mod Suite release exists (nothing about",
    "you is sent) and, if so, offers it at the main menu. \"check_for_updates\": false in",
    "reframework/data/SF6_Update_data/state.json turns this off.",
    "",
    "INSTALL: Fluffy Mod Manager (install this zip as a mod), or copy reframework/ into the game folder.",
    "REQUIREMENTS: REFramework in dinput8.dll, official build 1.5.8 or newer (plugin API 1.10).",
    "",
])

CC_README = CRLF.join([
    "SF6 Custom Combos v%s",
    "=====================",
    "",
    "Your own combos as trials, in the game's own Combo Trial screens: Fighting Ground > Practice > Custom Combos, then a",
    "fighter. A trial has the game's recipe, judge and example (Watch Example), and Reset Battle.",
    "",
    "RECORD A COMBO: the first row of every tab is the recording slot, \"[REC] Record a combo\". Play the combo there: it is",
    "saved as a trial of that tab.",
    "FROM A REPLAY: in a replay's pause menu, Start Combo Recording. Every finished combo of either player is then kept, over",
    "several rounds (a combo that ends the round is kept whole), until Save Combo Recording (or Cancel Recording). Each one",
    "becomes a trial of its fighter, its title crediting the player: \"<Fighter> (Replay, <player's name>)\".",
    "THE LIST: T (pad Y) on a trial: Rename, Move to another tab, Delete. Names of any length scroll.",
    "IN A TRIAL: in its pause menu, T (pad Y) turns Auto Reset On Fail on or off (a dropped combo starts again by itself),",
    "R (pad X) shows Training's Frame Meter. Both are kept in reframework/data/SF6_CustomTrials_data/config.json.",
    "CLEARS: a custom trial is marked cleared only when you clear that trial (kept in _cleared.json of that folder); the",
    "official Combo Trials' clears stay apart and the game's save is never written for custom trials.",
    "",
    "THE COMBOS THAT COME WITH THE MOD: community combos from the SF6CM site, each credited to its author in its file",
    "(and in its title when the name has Latin letters). Only combos the game itself validated: it replayed each",
    "trial's example and its own judge passed every step. Your own trials sit beside them: each trial is one .json",
    "file of reframework/data/SF6_CustomTrials_data/<Fighter>/; a deleted one is kept in _trash/<Fighter>/ there.",
    "The _labels and _actions tables of that folder name and judge each fighter's moves: they come with the mod.",
    "The _actions tables are derived from cdjay's SF6_TOOLS_CC (MIT licence, github.com/cdjay/SF6_TOOLS_CC).",
    "",
    "REQUIRES the SF6 Native Core package (%s or newer) from the same release. Without it the mod stays off and",
    "REFramework's log says: custom_combos: off (needs the SF6 Native Core 0.9.14 or newer: its GUID texts)",
    "",
    "UPDATES: once per launch the game asks GitHub (github.com) whether a newer SF6 Mod Suite release exists (nothing about",
    "you is sent) and, if so, offers it at the main menu. \"check_for_updates\": false in",
    "reframework/data/SF6_Update_data/state.json turns this off.",
    "",
    "INSTALL: Fluffy Mod Manager (install this zip as a mod), or copy reframework/ into the game folder.",
    "REQUIREMENTS: REFramework in dinput8.dll, official build 1.5.8 or newer (plugin API 1.10).",
    "",
])

TL_README = CRLF.join([
    "SF6 Training Lab v%s",
    "====================",
    "",
    "Hitbox display, drawn by the game's own interface (no overlay window): hitboxes, hurtboxes, pushboxes, throw boxes,",
    "throwable boxes, proximity, unique and clash boxes, in the colours of the community's hitbox viewers. In Training,",
    "hurtboxes take the colour of the fighter's frame state from the Frame Meter: startup green, recovery blue, hitstun",
    "yellow. The boxes are drawn under the battle HUD and hidden while the game is paused.",
    "",
    "TURN IT ON: Training pause menu > Screen Display Settings > Display Hitbox, right under Virtual Controller:",
    "Off / Player / Dummy / Both (Off by default). The choice is kept in reframework/data/SF6_TrainingLab/config.json and",
    "applies to every battle until set back to Off.",
    "",
    "PLAYER AND DUMMY (1.5.1): the rows, shortcuts and messages name the player and the dummy (P1 and P2 before). On the",
    "2P side, Player is the 2P side and Dummy the 1P side; a change of side takes effect at once.",
    "",
    "PERFECT PARRY: the Perfect Parry row under it (Off / Player / Dummy / Both) judges each parry of the chosen one:",
    "PERFECT, EARLY or LATE by frames, LOCKED when pressed again too soon, shown in the game's own side notice.",
    "",
    "DISPLAY DISTANCE (1.4.0): the row under Perfect Parry (Off / Player / Dummy / Both, Off by default) draws, for the",
    "chosen side, the distance to the opponent's nearest hurtbox, cut into that side's zones: red up to the range of its",
    "2MK, orange up to its 5HK, yellow 50 cm past the longer one, green beyond, with \"Player Red Zone\" and the move by the",
    "end of the line (the moves as the game's own input icons). The layout is the Lua Distance Viewer's. Ranges come from",
    "the game's own files. The distance shows five decimals, its digits in fixed places. Training only.",
    "",
    "DISTANCE ZONES (1.4.0): X on the Display Distance row opens a window with, for the player and the dummy, Red Zone and",
    "Orange Zone (Confirm opens the game's move list to choose the move whose reach ends the zone: Normal Moves, Unique",
    "Attacks, Special Moves, Super Arts and the Normal Throw, by strength; a projectile that crosses the whole screen gives",
    "a zone that covers every distance. The list shows only the tabs that hold a move with a known range. A move with no",
    "range (a counter, a parry, a stance, a recording...) is refused, the guide line says why and the zone keeps its move)",
    "and Yellow Offset (0 to 300 cm, how far past the longer of the two the yellow zone reaches). The choices are kept per",
    "role and character in reframework/data/SF6_TrainingLab/distance_zones.json. The move list opens on the zone's",
    "current move.",
    "",
    "PLACE AT RANGE (1.4.4): X on a zone row of that window (the key bar shows \"Place at Range\") moves both fighters so that",
    "the distance shown for the row's player or dummy is the zone's: Red Zone the red move's reach, Orange Zone the orange",
    "move's, Yellow Offset the end of the yellow zone. Both keep their sides and their midpoint, shifted together at a wall;",
    "the pause menu then closes. A zone with no distance a stage can hold (no move, a projectile that crosses the whole",
    "screen) has no X. A fighter still moving (a hit's pushback, a dash) moves on from the placed position.",
    "",
    "SHORTCUTS (1.4.6): four rows of the game's own Training > Shortcut Settings, after the game's, bound there like the",
    "game's (a pad button or a key, with or without Function; off until you turn them on; the game allows one shortcut per",
    "button). Display Hitbox and Display Distance step their Screen Display Settings row: Off, Player, Dummy, Both. Switch",
    "Distance Zone chooses, in turn, Player Red Zone, Player Orange Zone, Dummy Red Zone, Dummy Orange Zone. Place at",
    "Range places both fighters at the chosen zone's distance during the fight, as X on that zone's row does. Each shows",
    "its result in the game's own shortcut message at the bottom right, the player or the dummy named by its fighter",
    "(\"Switched to Zangief (Dummy) Red Zone: 2MK\").",
    "The bindings are kept in reframework/data/sf6core/shortcuts.json; the game's own save never holds these rows (they",
    "are taken out before each of its saves and put back after).",
    "",
    "FOOTSIES (1.5.0 as Auto Activate; 1.5.2 its own section): \"Footsies Settings\" in the pause menu, right after",
    "Reversal Settings (Native Core 0.9.52 or newer). Start Footsies closes the menu and starts it: the dummy answers by",
    "itself when the player walks into the reach of its Main Slot's move, and the game's PLAY icon shows top-left. Opening",
    "the pause menu stops it (resuming does not start it again). Then the Main Slot and Slots 2-5, each a slot row as in",
    "the game's Reversal Settings: Y turns a slot On or Off, Confirm picks its move in the game's move list of the dummy's",
    "character (Slots 2-5 may also hold a Common Action: a walk, a dash, a jump, Drive Parry, Drive Impact), X opens the",
    "slot's rows in the game's own in-place list: Delay Min and Delay Max (-60 to 120 frames, each answer draws its wait",
    "between them; below 0 the reach grows 4%% per frame and the answer comes at once), Random Selection Rate (0 to 10, the",
    "slot's chance in the draw; 0: never drawn) and Do Nothing (drawn, the dummy does nothing that time; the Main Slot",
    "keeps its move for the reach). Moves are played the way the game's Reversal Settings plays them (no typed input).",
    "Then Delay Cancel and Footwork (Off / Manual / Random) with its five lengths. With an older Native Core the same",
    "settings are the Footsies row of Screen Display Settings (On starts it once the menu is closed), its X opening them in",
    "a window. The dummy's distance display shows the Main Slot's reach only. The slots are kept per character in",
    "reframework/data/SF6_TrainingLab/auto_activate.json; Footsies itself always starts Off. A fifth shortcut, Footsies,",
    "turns it On or Off in the fight (\"Footsies: On\", with the PLAY icon); a sixth, Footwork, steps its Footwork row.",
    "Every Footsies text follows the game's text language (its fourteen languages).",
    "",
    "HIT CONFIRM (1.6.0): \"Advanced Training\" in the pause menu, right after Basic Training (Native Core 0.9.61 or newer),",
    "holds Hit Confirm; Confirm on it opens its window: Block Rate (0 to 100%%, the chance that the dummy blocks the first",
    "hit of an attempt), Trials (10 to 200), Start, Stop, Back. Start closes the menu, places both fighters at the centre and",
    "starts a session: land a first hit, then continue the combo only when it hit and stop when it was blocked. Each",
    "attempt ends with one of six verdicts, shown in the game's Attack Data panel (turned on for the session) with the",
    "score, the hit and block success rates and the trial number; the round timer counts the trials left. Success: Hit",
    "Confirm (the combo went on after a hit), Block Confirmed (stopped after a block), Safe (a gapless Drive Rush",
    "blockstring). Fail: Hit Not Confirmed, On Block Misconfirm (another move after a block), Gap Detected after a Drive",
    "Rush. Pausing does not stop a session; Stop ends it, and the dummy's guard, the start position, the panel and the",
    "timer come back as they were. Start during a session starts it again from zero. Each finished or stopped session",
    "adds a line to reframework/data/SF6_TrainingLab/hit_confirm_stats.tsv.",
    "",
    "POST GUARD (1.7.0): Advanced Training's second row; Confirm on it opens its window: Trials (10 to 200), Reset, Start,",
    "Stop, Back. Start closes the menu, places both fighters at the centre, holds the dummy on Guard All and starts a",
    "session: attack into the dummy's guard; once it has blocked, the dummy does what the game's own Reversal Settings make",
    "it do (set its answer there) and you answer it. Success: Throw, Perfect Parry, Punish, DI Counter. Fail: Got Hit,",
    "Attacked Into Parry, Missed Parry Punish, Crushed By DI, Missed DI Counter, Missed Anti-Air, Missed Whiff Punish. A",
    "dummy that does nothing after blocking gives no verdict. Reset (Off / On / Instant, On by default) puts both fighters",
    "back at their start position after each verdict: On once the action in progress has ended (both fighters' combo and",
    "parry counts back to 0 and both back to neutral, ten seconds at most), Instant at once, Off never; no new attempt",
    "starts while it waits. The panel, the timer, Stop and Start work as in Hit Confirm; Stop puts back exactly what the",
    "session changed (the dummy's guard, the start position, the Attack Data display). Each finished or stopped session",
    "adds a line to reframework/data/SF6_TrainingLab/post_guard_stats.tsv.",
    "",
    "REACTION DRILLS (1.7.0): Advanced Training's third row, the same window. Start closes the menu, places both fighters",
    "at the centre, sets the dummy's guard to No Guard and its recording playback to repeat, and starts a session: the",
    "dummy plays your active recording slots (record them and turn them on in the game's Recording Settings; the game",
    "draws a slot by its weights) and you interrupt each of its attacks before it ends. Success: Interrupt, Perfect",
    "Parry, DI Counter (your Drive Impact against its Drive Impact). Fail: Got Hit, You Blocked, Not Interrupted,",
    "Unsafe DR Cancel, DI On A Normal Move (your Drive Impact against any other attack). The panel adds each slot's",
    "success rate; when nothing plays it says so and nothing is judged.",
    "Reset works as in Post Guard (no recording is started again while it waits). Stop ends the session and puts back",
    "the guard, the repeat setting, the playback as it was before Start (stopped, or playing), the start position, the",
    "panel and the timer (the slots stay as they are); each finished or stopped session adds a line to",
    "reframework/data/SF6_TrainingLab/reaction_drills_stats.tsv.",
    "Only one of Hit Confirm, Post Guard, Reaction Drills and Footsies runs at a time: starting one stops the other.",
    "",
    "HP RULER (1.8.0): Training > Screen Display Settings > Show Ruler (Off / Player / Dummy / Both, Off by default)",
    "draws a ruler on the chosen fighters' Vitality Gauges: a mark every 100 vitality, longer ones every 500 and 1,000,",
    "1K / 2K... labels and a mark at the fighter's maximum. Its place, colour and mark angle follow the Battle HUD Design",
    "chosen in the game's Options (one tuned layout per design) and move with the upper Battle HUD's Adjust Placement. It",
    "is read again when the HUD design changes, when the pause menu closes and at each new fight, never on a timer. Shown",
    "in Training only, while the gauges are on screen.",
    "",
    "SETTINGS (reframework/data/SF6_TrainingLab/config.json, read again a few seconds after it changes):",
    "  \"display\": 0 Off (default), 1 Player, 2 Dummy, 3 Both (the menu row writes it)",
    "  \"distance\": 0 Off (default), 1 Player, 2 Dummy, 3 Both (the menu row writes it)",
    "  \"ruler\": 0 Off (default), 1 Player, 2 Dummy, 3 Both (the Show Ruler row writes it)",
    "  \"auto_activate\": no longer used since 1.5.2 (Footsies always starts Off; the key is left as it is)",
    "  \"hc_block_rate\" (50) and \"hc_trials\" (100): Hit Confirm's Block Rate and Trials (its window writes them)",
    "  \"pg_trials\" (20) and \"rd_trials\" (20): Post Guard's and Reaction Drills' Trials (their windows write them)",
    "  \"pg_reset\" and \"rd_reset\": their Reset, 0 Off, 1 On (default), 2 Instant (their windows write them)",
    "  \"distance_font\" (20), \"distance_label_font\" (40), \"distance_decimals\" (5),",
    "  \"distance_font_slot\" (6: the game's font of the fighters' names),",
    "  \"distance_title_lift\" (2), \"distance_title_letter_space\" (-3), \"distance_letter_space\" (-1)",
    "  \"distance_text_shadow\" (false), \"distance_text_host\" (\"\": the attack data panel's GUI)",
    "  \"kinds\": {\"hitbox\": true, \"hurtbox\": true, \"pushbox\": true, \"throwbox\": true, \"throwhurtbox\": true,",
    "            \"proximity\": true, \"uniquebox\": true, \"clash\": true}: one switch per kind of box",
    "  \"fill\": false draws the outlines only; \"line_px\": the outline's thickness in screen pixels (1)",
    "  \"renderer\": \"primitive\" draws the boxes as 3D quads instead of interface rectangles (a fallback)",
    "  \"enabled\": false turns the mod off",
    "A reframework/data/native_boxes.json of an earlier test build is copied there once, its settings kept.",
    "",
    "REQUIRES the SF6 Native Core package (%s or newer) from the same release (the in-game updater installs both). With",
    "a core older than 0.9.47 only two of the six shortcuts are listed, older than 0.9.46 none, older than 0.9.45 Place",
    "at Range is missing and the move",
    "list opens on the dummy's reversal move, older than",
    "0.9.44 the move list of the Distance Zones menu shows every tab, older than 0.9.43 the menu is",
    "missing, older than 0.9.38 the Display rows too (REFramework's",
    "log says: [TrainingLab] (menu) the Native Core has no ...); without the core the default renderer draws nothing.",
    "",
    "UPDATES: once per launch the game asks GitHub (github.com) whether a newer SF6 Mod Suite release exists (nothing about",
    "you is sent) and, if so, offers it at the main menu. \"check_for_updates\": false in",
    "reframework/data/SF6_Update_data/state.json turns this off.",
    "",
    "INSTALL: Fluffy Mod Manager (install this zip as a mod), or copy reframework/ into the game folder.",
    "REQUIREMENTS: REFramework in dinput8.dll, official build 1.5.8 or newer (plugin API 1.10).",
    "LOG: REFramework's log, lines starting with [TrainingLab]",
    "",
])

def vtuple(v):
    return tuple(int(x) for x in re.match(r"\d+(?:\.\d+)*", v).group(0).split("."))

def cc_fighters():
    """{folder: fighter id} of custom_combos/cc_trials.hpp kFighters: the folders the DLL reads."""
    src = open(os.path.join(CC, "cc_trials.hpp"), encoding="utf-8").read()
    m = re.search(r"kFighters\[\]\s*=\s*\{(.*?)\};", src, re.S)
    if not m:
        sys.exit("Custom Combos: kFighters not found in custom_combos/cc_trials.hpp")
    f = {d: int(i) for i, d in re.findall(r'\{\s*(\d+)\s*,\s*"([^"]+)"\s*\}', m.group(1))}
    if len(f) < 30:
        sys.exit("Custom Combos: kFighters of cc_trials.hpp reads as %d fighters" % len(f))
    return f

# The keys of the tables: what the DLL reads (cc_labels.hpp load_labels, cc_take.hpp rec_labels, cc_trials.hpp end_delay),
# with fighter_id (checked here) and _actions' _source (its origin, cdjay's MIT data). A skill of _labels: cmd and m only.
CC_KEYS = {"_labels": {"fighter_id", "slots", "actions", "modern", "assist", "skills", "chains", "returns", "moved"},
           "_actions": {"_source", "fighter_id", "groups"}}
CC_SKILL_KEYS = {"cmd", "m"}

CC_PRIVATE = re.compile(rb"[A-Za-z]:[\\/]|\\\\\\\\|[\\/]Users[\\/]|://|127\.0\.0\.1|localhost", re.I)

# A shipped trial: an import (source "sf6cm:<id>"), never a recording, with only the keys an import holds.
CC_TRIAL_KEYS = {"schema", "character", "fighter_id", "control", "gauges", "steps", "start", "demo", "end_delay", "source",
                 "author", "notes", "title", "level", "order", "dummy_counter", "dummy", "recipe", "unique"}
# "unique": the fighter's own gauge at the trial's start (Ryu's Denjin Charge on: { "type": 1, "timer": 1 }), a setting
# the DLL reads like "gauges"; an import carries it when its combo was recorded with that state.

def cc_trial_check(rel, j, fighters):
    """the reason a file of <Fighter>/ may not ship, or None"""
    d = rel.split("/")[0]
    if j.get("schema") != "sf6.custom-trial.v1":
        return "is no sf6.custom-trial.v1"
    if j.get("character") != d or j.get("fighter_id") != fighters[d]:
        return "names another fighter than its folder"
    if j.get("recorded") or not re.fullmatch(r"sf6cm:[0-9a-f]{8,64}", str(j.get("source") or "")):
        return "is no import (a recording or a trial of the owner's does not ship)"
    if "unique" in j and not (isinstance(j["unique"], dict) and all(isinstance(v, (int, float)) and not isinstance(v, bool) for v in j["unique"].values())):
        return "has a \"unique\" setting that is not a set of numbers"
    extra = set(j) - CC_TRIAL_KEYS
    if extra:
        return "holds keys an import does not have: " + ", ".join(sorted(extra)[:6])
    if not j.get("steps") or not isinstance(j.get("demo"), dict) or not (j["demo"].get("rle") or j["demo"].get("timeline")):
        return "has no steps or no example"
    if j.get("level") not in (0, 1, 2) or j.get("control") not in ("classic", "modern"):
        return "has no level or control type the lists know"
    # "recipe": the fighters' start values the DLL writes on the mission (apply_recipe_raw): { "teams": [ {name: number} ] }
    if "recipe" in j:
        r = j["recipe"]
        teams = r.get("teams") if isinstance(r, dict) and set(r) == {"teams"} else None
        if not isinstance(teams, list) or not 1 <= len(teams) <= 2 or not all(
                isinstance(t, dict) and all(isinstance(k, str) and isinstance(v, int) and not isinstance(v, bool) for k, v in t.items())
                for t in teams):
            return "has a recipe that is not { teams: [ { name: number } ] }"
    return None

def cc_data():
    """[(path in the zip, bytes)]: the tables of custom_combos/data/SF6_CustomTrials_data and its trials, after their checks
    (docstring)."""
    top = os.path.join(REPO, *CC_DATA_REL.split("/"))
    if not os.path.isdir(top):
        sys.exit("Custom Combos: missing " + CC_DATA_REL)
    fighters = cc_fighters()
    want = {"_end_delays.json": None}
    for d, i in fighters.items():
        want["_labels/%s.json" % d] = i
        want["_actions/%s.json" % d] = i
    found, trials = {}, {}
    for root, _, names in os.walk(top):
        for n in names:
            rel = os.path.relpath(os.path.join(root, n), top).replace(os.sep, "/")
            parts = rel.split("/")
            if len(parts) == 2 and parts[0] in fighters and re.fullmatch(r"[0-9a-f]{8,64}\.json", parts[1]):
                trials[rel] = os.path.join(root, n)
                continue
            if rel not in want:
                sys.exit("Custom Combos: %s/%s is neither a table the DLL reads nor an import's trial (no recording, "
                         "config.json, editor or lab file ships)" % (CC_DATA_REL, rel))
            found[rel] = os.path.join(root, n)
    missing = sorted(set(want) - set(found))
    if missing:
        sys.exit("Custom Combos: missing %s" % ", ".join(missing[:6]))
    out = []
    for rel in sorted(found):
        data = open(found[rel], "rb").read().replace(b"\r\n", b"\n")
        try:
            j = json.loads(data.decode("utf-8-sig"))
        except ValueError as e:
            sys.exit("Custom Combos: %s: %s" % (rel, e))
        if not isinstance(j, dict) or not j:
            sys.exit("Custom Combos: %s is no JSON object" % rel)
        if want[rel] is not None and j.get("fighter_id") != want[rel]:
            sys.exit("Custom Combos: %s says fighter_id %r, kFighters %d" % (rel, j.get("fighter_id"), want[rel]))
        kind = rel.split("/")[0]
        extra = set(j) - CC_KEYS[kind] if kind in CC_KEYS else set()
        if kind == "_labels":
            for s in (j.get("skills") or {}).values():
                extra |= set(s) - CC_SKILL_KEYS if isinstance(s, dict) else {"a skill that is no object"}
        elif rel == "_end_delays.json":
            for f in j.values():
                extra |= set(f) - {"a", "s"} if isinstance(f, dict) else {"a fighter that is no object"}
                for m in (f.values() if isinstance(f, dict) else ()):
                    if not isinstance(m, dict) or not all(isinstance(x, int) for x in m.values()):
                        extra.add("a delay that is no number")
        if extra:
            sys.exit("Custom Combos: %s holds what the DLL never reads: %s" % (rel, ", ".join(sorted(extra)[:6])))
        m = CC_PRIVATE.search(data)
        if m:
            sys.exit("Custom Combos: %s holds a path or an address (%r)" % (rel, m.group(0)))
        out.append((G_CC_DATA + "/" + rel, data))
    for rel in sorted(trials):
        data = open(trials[rel], "rb").read().replace(b"\r\n", b"\n")
        try:
            j = json.loads(data.decode("utf-8-sig"))
        except ValueError as e:
            sys.exit("Custom Combos: %s: %s" % (rel, e))
        why = cc_trial_check(rel, j, fighters) if isinstance(j, dict) else "is no JSON object"
        if why:
            sys.exit("Custom Combos: %s %s" % (rel, why))
        m = CC_PRIVATE.search(data)
        if m:
            sys.exit("Custom Combos: %s holds a path or an address (%r)" % (rel, m.group(0)))
        out.append((G_CC_DATA + "/" + rel, data))
    return out

def cc_package(out_dir, version, core_v, data):
    print("== SF6 Custom Combos %s" % version)
    if vtuple(core_v) < vtuple(CC_MIN_CORE):
        sys.exit("Custom Combos: needs the SF6 Native Core %s, the release's is %s" % (CC_MIN_CORE, core_v))
    out = os.path.join(out_dir, "SF6_CustomCombos_%s.zip" % version)
    write_zip(out,
              "name=SF6 Custom Combos\nversion=%s\ndescription=Your own combos as trials in the game's Combo Trial screens (Fighting Ground > Practice > Custom Combos): record them in the recording slot or from a replay, then rename, move or delete them. Ships no combo list. Requires SF6 Native Core %s or newer.\nauthor=Wael\nNameAsBundle=SF6 Custom Combos\n" % (version, CC_MIN_CORE),
              CC_README % (version, CC_MIN_CORE),
              [(os.path.join(REPO, "build", "custom_combos", "SF6_CustomCombos.dll"), "reframework/plugins/SF6_CustomCombos.dll")],
              texts=data)
    n_trials = sum(1 for p, _ in data if "/_" not in p[len(G_CC_DATA):])
    by = {}
    for p, _ in data:
        if "/_" not in p[len(G_CC_DATA):]:
            by[p.split("/")[-2]] = by.get(p.split("/")[-2], 0) + 1
    print("  %d files under %s/ (%d bytes): _labels and _actions for %d fighters, _end_delays.json; %d trial(s) the game "
          "validated (%s); no config.json"
          % (len(data), G_CC_DATA, sum(len(b) for _, b in data), (len(data) - n_trials - 1) // 2, n_trials,
             ", ".join("%s %d" % kv for kv in sorted(by.items())) or "none"))
    return out

def tl_package(out_dir, version, core_v):
    print("== SF6 Training Lab %s" % version)
    if vtuple(core_v) < vtuple(TL_MIN_CORE):
        sys.exit("Training Lab: needs the SF6 Native Core %s (pm_game_row, the Distance Zones menu), the release's is %s" % (TL_MIN_CORE, core_v))
    out = os.path.join(out_dir, "SF6_TrainingLab_%s.zip" % version)
    write_zip(out,
              "name=SF6 Training Lab\nversion=%s\ndescription=Hitbox display drawn by the game's own interface, turned on in Training > Screen Display Settings > Display Hitbox (Off / Player / Dummy / Both), a Perfect Parry timing verdict (Perfect Parry row), and Display Distance (the distance to the opponent's nearest hurtbox, coloured by red / orange / yellow zones; X on its row sets each player's zone moves, normals, specials, super arts and projectiles, and yellow offset, per character; X on a zone row places both fighters at that zone's distance; Footsies (its own pause-menu section, Footsies Settings): the dummy answers by itself when the player walks into its move's reach, with footwork, reaction delay and a weighted draw of moves; six shortcuts in Training > Shortcut Settings: Display Hitbox, Display Distance, Switch Distance Zone, Place at Range, Footsies, Footwork; Advanced Training > Hit Confirm: the dummy blocks the first hit at a chosen rate, the player continues the combo only when it hit, six verdicts and a score in the Attack Data panel; Advanced Training > Post Guard: attack into the dummy's guard, then answer what its Reversal Settings make it do after blocking; Advanced Training > Reaction Drills: the dummy plays the player's recording slots, the player interrupts each attack; Show Ruler: a ruler with marks every 100 / 500 / 1,000 vitality on the chosen fighters' Vitality Gauges, placed per Battle HUD Design). Requires SF6 Native Core %s or newer.\nauthor=Wael\nNameAsBundle=SF6 Training Lab\n" % (version, TL_MIN_CORE),
              TL_README % (version, TL_MIN_CORE),
              [(os.path.join(REPO, "build", "traininglab", "SF6_TrainingLab.dll"), G_TL_DLL)])
    print("  no config.json shipped (the DLL makes it: an update keeps the player's); needs SF6 Native Core %s" % TL_MIN_CORE)
    return out

def write_zip(out, modinfo, readme, files, dirs=(), texts=()):
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("modinfo.ini", modinfo)
        z.writestr("README.txt", readme)
        for name, text in texts:                      # extra text files (name inside the zip, content)
            z.writestr(name, text)
        for d in dirs:                                # empty folders shipped as they are (like costume_mods/<Character>/)
            zi = zipfile.ZipInfo(d if d.endswith("/") else d + "/")
            zi.external_attr = (0o40755 << 16) | 0x10
            z.writestr(zi, b"")
        for src, dst in files:
            if not os.path.exists(src): sys.exit("missing: " + src)
            z.write(src, dst)
            print("  %-62s %10d  %s" % (dst, os.path.getsize(src), sha(src)))
    print("zip:", out, os.path.getsize(out), "bytes")

def game_paths(zp):
    with zipfile.ZipFile(zp) as z:
        return {n for n in z.namelist() if not n.endswith("/") and n not in ("modinfo.ini", "README.txt")}

# ---- SF6 Recording Manager (crsm/) ------------------------------------------------------------------------------------
def crsm_fail(msg):
    sys.exit("SF6 Recording Manager: " + msg)

def git_rc(*args):
    try:
        return subprocess.run(["git", "-C", REPO] + list(args), capture_output=True, text=True).returncode
    except OSError:
        return None

def crsm_config():
    """(bytes, key) of the local crsm/package/config.json, after its checks."""
    path = os.path.join(REPO, *CRSM_CONFIG_REL.split("/"))
    if not os.path.exists(path):
        crsm_fail("missing %s (the local, git-ignored Community config with the Worker's API key: copy "
                  "crsm/package/config.example.json, fill it; it never goes into git), or use --without-crsm" % CRSM_CONFIG_REL)
    if git_rc("ls-files", "--error-unmatch", CRSM_CONFIG_REL) == 0:
        crsm_fail(CRSM_CONFIG_REL + " is tracked by git: it must stay local (.gitignore)")
    if git_rc("check-ignore", "-q", CRSM_CONFIG_REL) not in (0, None):
        crsm_fail(CRSM_CONFIG_REL + " is not ignored by git (.gitignore must list it)")
    data = open(path, "rb").read()
    try:
        cfg = json.loads(data.decode("utf-8-sig"))
    except ValueError as e:
        crsm_fail("config.json is not JSON: %s" % e)
    key, base = cfg.get("api_key"), cfg.get("api_base")
    if not isinstance(key, str) or len(key) < 8 or key.startswith("<"):
        crsm_fail("config.json has no real api_key (still the template?)")
    if not isinstance(base, str) or not base.startswith("https://"):
        crsm_fail("config.json has no https api_base")
    return data, key

def crsm_dll(version):
    dll = os.path.join(REPO, "build", "crsm", "SF6_CRSMNative.dll")
    if not os.path.exists(dll):
        crsm_fail("missing %s: run build.bat (or crsm\\build.bat) first" % dll)
    t = os.path.getmtime(dll)
    for root, _, names in os.walk(os.path.join(CRSM, "src")):
        for n in names:
            p = os.path.join(root, n)
            if os.path.getmtime(p) > t:
                crsm_fail("the DLL is older than %s: run build.bat first" % os.path.relpath(p, REPO))
    if version.encode("ascii") not in open(dll, "rb").read():
        crsm_fail("the DLL does not hold the version string %s: run build.bat first" % version)
    return dll

def crsm_settings():
    path = os.path.join(CRSM, "package", "settings.json")
    try:
        j = json.loads(open(path, "rb").read().decode("utf-8"))
    except ValueError as e:
        crsm_fail("%s: %s" % (path, e))
    owners = j.get("owners")
    if not isinstance(owners, dict) or sorted(owners) != sorted(CRSM_OWNERS) or any(v != "native" for v in owners.values()) \
            or j.get("standalone") != "auto":
        crsm_fail("crsm/package/settings.json: the package needs the six owners \"native\" and \"standalone\": \"auto\"")
    return path

def crsm_text(name, version, crlf):
    s = open(os.path.join(CRSM, "package", name), encoding="utf-8").read()
    s = s.replace("@VERSION@", version).replace("@CORE@", CRSM_MIN_CORE).replace("\r\n", "\n")
    m = re.search(r"@[A-Z]+@", s)
    if m:
        crsm_fail("crsm/package/%s: unknown placeholder %s" % (name, m.group(0)))
    return s.replace("\n", CRLF) if crlf else s

def crsm_package(out_dir):
    version = version_in(os.path.join(CRSM, "src", "common.cpp"), r'kVersion\s*=\s*"([^"]+)"')
    print("== SF6 Recording Manager %s" % version)
    dll = crsm_dll(version)
    locale = os.path.join(CRSM, "data", "SF6_CRSM_data", "locale.json")
    json.loads(open(locale, "rb").read().decode("utf-8-sig"))
    config, key = crsm_config()
    settings = crsm_settings()
    modinfo, readme = crsm_text("modinfo.ini", version, False), crsm_text("README.txt", version, True)
    files = [(dll, "reframework/plugins/SF6_CRSMNative.dll"),
             (locale, "reframework/data/SF6_CRSM_data/locale.json"),
             (settings, "reframework/data/SF6_CRSMNative_data/settings.json"),
             (os.path.join(REPO, *CRSM_CONFIG_REL.split("/")), G_CRSM_CONFIG)]
    dsts = [d for _, d in files]
    if len(set(d.lower() for d in dsts)) != len(dsts):
        crsm_fail("a path appears twice")
    for _, dst in files:
        for test, why in CRSM_FORBIDDEN:
            if test(dst):
                crsm_fail("%s is forbidden: %s" % (dst, why))
    k = key.encode("utf-8")
    for name, data in [("modinfo.ini", modinfo.encode("utf-8")), ("README.txt", readme.encode("utf-8"))] + \
                      [(dst, open(src, "rb").read()) for src, dst in files if dst != G_CRSM_CONFIG]:
        if k in data:
            crsm_fail("the API key appears in %s" % name)
    if open(files[-1][0], "rb").read() != config:
        crsm_fail(CRSM_CONFIG_REL + " changed while packaging")
    out = os.path.join(out_dir, "SF6_CRSM_%s.zip" % version)
    write_zip(out, modinfo, readme, files)
    print("  API key only in %s; no identity.json, no Lua, no bridge DLL; needs SF6 Native Core %s" % (G_CRSM_CONFIG, CRSM_MIN_CORE))
    return out

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--version", required=True, help="the Slots Loader version")
    ap.add_argument("--game", default=None, help="game folder (for the genuine AMD library), passed to make_fluffy_package.py")
    ap.add_argument("--out", default=os.path.join(REPO, "build", "release"))
    ap.add_argument("--without-crsm", action="store_true", help="skip the Recording Manager (no local crsm/package/config.json)")
    ap.add_argument("--without-report", action="store_true", help="no report_mod.dll in the Slots Loader's package (no local crsm/package/config.json)")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    # the players' notes go into the Native Core's zip as changelog.json: checked before anything is built (a line or a
    # release too long: make_manifest.py NOTES_MAX_RELEASE)
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    from make_manifest import check_notes_file
    print("release notes: %d releases, lengths checked" % check_notes_file())

    core_v = version_in(os.path.join(REPO, "core", "src", "sf6core.cpp"), r'CORE_VERSION\s*=\s*"([^"]+)"')
    cm_v = version_in(os.path.join(REPO, "colormod", "src", "common.cpp"), r'kVersion\s*=\s*"([^"]+)"')
    pm_v = version_in(os.path.join(REPO, "profile_mod", "profile_mod.cpp"), r'kVersion\s*=\s*"([^"]+)"')
    # the Slots Loader's version is what its plugin reports to the in-game updater (sf6suite_package_version)
    sl_v = version_in(os.path.join(REPO, "plugin", "src", "version.hpp"), r'kPackageVersion\s*=\s*"([^"]+)"')
    if sl_v != a.version:
        sys.exit("Slots Loader: plugin/src/version.hpp says %s, --version %s: set kPackageVersion to the release's version" % (sl_v, a.version))

    # what build.bat compiles for each DLL: nothing stale goes into a zip
    common = ("common", CODE)
    core_api = ("core/include", HEADERS)
    signature = ("common/third_party/monocypher", CODE)     # the updater's signature check (Ed25519), in the core and the plugin
    check_fresh("Native Core", "build/core/sf6core_native.dll", [("core/src", CODE), core_api, ("updater/src", CODE), ("plugin/src/scroll_logic.hpp", CODE), signature], core_v)
    check_fresh("Slots Loader (proxy)", "build/amd_ags_x64.dll", [("costumes/loader", CODE), ("stages/loader", CODE), ("proxy", CODE), common])
    updater = ("updater/src", CODE)        # the in-game updater, in the core and the plugin
    check_fresh("Slots Loader (plugin)", "build/SF6_CostumeSlotsNative.dll", [("plugin/src", CODE), ("plugin/include", HEADERS), core_api, updater, signature], sl_v)
    check_fresh("Color Mod", "build/colormod/SF6_ColorModNative.dll", [("colormod/src", CODE), common, core_api, ("costumes/loader", HEADERS)], cm_v)
    check_fresh("Profile Mod", "build/profile_mod/profile_mod.dll", [("profile_mod", CODE), core_api])
    cc_v = version_in(os.path.join(CC, "custom_combos.cpp"), r'kVersion\s*=\s*"([^"]+)"')
    check_fresh("Custom Combos", "build/custom_combos/SF6_CustomCombos.dll", [("custom_combos", CODE), core_api, ("plugin/include", HEADERS)], cc_v)
    cc_tables = cc_data()
    tl_v = version_in(os.path.join(TL, "src", "version.hpp"), r'kVersion\s*=\s*"([^"]+)"')
    check_fresh("Training Lab", "build/traininglab/SF6_TrainingLab.dll",
                [("traininglab/src", CODE), core_api, ("core/third_party/reframework/include", HEADERS)], tl_v)
    if not a.without_report:
        rm_v = version_in(os.path.join(REPO, "report_mod", "src", "host.cpp"), r'kVersion\s*=\s*"([^"]+)"')
        check_fresh("Report a bug", "build/report_mod/report_mod.dll", [("report_mod/src", CODE), ("crsm/src", CODE), ("plugin/src/scroll_logic.hpp", CODE), core_api], rm_v)

    print("== SF6 Native Core %s" % core_v)
    core_zip = os.path.join(a.out, "SF6_NativeCore_%s.zip" % core_v)
    write_zip(core_zip,
              "name=SF6 Native Core\nversion=%s\ndescription=Shared native-UI core of the SF6 mods (SF6 Color Mod and SF6 Recording Manager need it). Changes nothing on its own.\nauthor=Wael\nNameAsBundle=SF6 Native Core\n" % core_v,
              CORE_README % core_v,
              [(os.path.join(REPO, "build", "core", "sf6core_native.dll"), "reframework/plugins/sf6core_native.dll"),
               # The crash report script, so that an update made in game brings it: under reframework/data/sf6core/ and
               # not at the game's root, because the updaters already installed refuse a root file they do not know
               # (update_logic.cpp kRootFiles) and would stop the whole update.
               (os.path.join(REPO, "tools", "crash_report", "SF6_CrashReport.bat"), "reframework/data/sf6core/SF6_CrashReport.bat"),
               # The players' release notes: the News screen's OverDrive Changelog tab (core/src/news.cpp)
               (os.path.join(REPO, "packaging", "release_notes.json"), "reframework/data/sf6core/changelog.json")])

    print("== SF6 Color Mod %s" % cm_v)
    cm_zip = os.path.join(a.out, "SF6_ColorMod_%s.zip" % cm_v)
    write_zip(cm_zip,
              "name=SF6 Color Mod\nversion=%s\ndescription=Extra costume colours, a colour editor and Drive colours per character and player, from the game's own menus. Requires SF6 Native Core %s or newer.\nauthor=Wael\nNameAsBundle=SF6 Color Mod\n" % (cm_v, core_v),
              COLORMOD_README % (cm_v, core_v),
              [(os.path.join(REPO, "build", "colormod", "SF6_ColorModNative.dll"), "reframework/plugins/SF6_ColorModNative.dll"),
               (os.path.join(REPO, "colormod", "data", "SF6_NativeLocale_data", "locale.json"), "reframework/data/SF6_NativeLocale_data/locale.json")] +
              # the VFX colour tables (tools/vfx_colour/make_tables.py): the stage loader makes every fighter's colour slots from them
              [(os.path.join(REPO, "colormod", "data", "SF6_ColorModNative_data", "vfx_colour", n), "reframework/data/SF6_ColorModNative_data/vfx_colour/" + n)
               for n in sorted(os.listdir(os.path.join(REPO, "colormod", "data", "SF6_ColorModNative_data", "vfx_colour"))) if n.endswith(".txt")],
              # reframework/color_mods: one folder per character + its usage text (the DLL creates them too if missing)
              dirs=["reframework/color_mods/%s" % n for n in CHARACTERS] + ["reframework/color_mods/all_chars"],
              texts=[("reframework/color_mods/README.txt", open(os.path.join(REPO, "colormod", "data", "color_mods_README.txt"), encoding="utf-8").read().replace("\r\n", "\n").replace("\n", CRLF))])

    print("== SF6 Profile Mod %s" % pm_v)
    pm_zip = os.path.join(a.out, "SF6_ProfileMod_%s.zip" % pm_v)
    write_zip(pm_zip,
              "name=SF6 Profile Mod\nversion=%s\ndescription=Opens the full Fighter Profile where the game opens the limited one (only what the server sent), swaps a shown Steam ID for the player's Steam name on a key press, shows each player's MR or LP in the Battle Hub Player List (with a MR sort, the chosen sort kept) and above the name plates in the Battle Hub (asks the game's server for the hub's Player List while you are in a hub; hub_plate_refresh=0 turns that off), and adds Zen Mode (a Battle Settings tab hiding ranks, points, win streaks and player details; needs a REFramework nightly build) with a Breathing tab (a guided cardiac coherence exercise on a calm full-screen page, an optional offer after Ranked sets, Chimes Volume in Options > Audio; the page's picture needs Slots Loader 1.32.0 or newer) and Force Replay Watching (Watch Replay alone at a Ranked set's end, the set's first game played; its row needs Slots Loader 1.34.0 or newer). Requires SF6 Native Core %s or newer.\nauthor=Wael\nNameAsBundle=SF6 Profile Mod\n" % (pm_v, PROFILE_MIN_CORE),
              PROFILE_README % (pm_v, PROFILE_MIN_CORE),
              [(os.path.join(REPO, "build", "profile_mod", "profile_mod.dll"), "reframework/plugins/profile_mod.dll"),
               # Zen breathing screen's pictures: the Slots Loader packs them (natives/stm/_suite/<name>.tex); replace zen_bg.png to change it
               (os.path.join(REPO, "profile_mod", "res", "zen_bg_1920.png"), "reframework/data/SF6_SuitePictures/zen_bg.png"),
               (os.path.join(REPO, "profile_mod", "res", "zen_dot.png"), "reframework/data/SF6_SuitePictures/zen_dot.png")])

    cc_zip = cc_package(a.out, cc_v, core_v, cc_tables)
    tl_zip = tl_package(a.out, tl_v, core_v)

    print("== SF6 Slots Loader %s" % a.version)
    sl_zip = os.path.join(a.out, "SF6_SlotsLoader_v%s.zip" % a.version)
    cmd = [sys.executable, os.path.join(HERE, "make_fluffy_package.py"), "--version", a.version, "--out", sl_zip]
    if a.game: cmd += ["--game", a.game]
    if a.without_report: cmd += ["--without-report"]
    if subprocess.call(cmd) != 0: sys.exit("make_fluffy_package.py failed")

    zips = {"core": core_zip, "colormod": cm_zip, "profile": pm_zip, "combos": cc_zip, "traininglab": tl_zip, "slots": sl_zip}
    if not a.without_crsm:
        zips["crsm"] = crsm_package(a.out)
    check_private(zips.values(), not a.without_report)
    print("key and address: only in their config.json files; no identity.json")
    paths = {k: game_paths(v) for k, v in zips.items()}
    names = list(paths)
    for i in range(len(names)):
        for j in range(i + 1, len(names)):
            both = paths[names[i]] & paths[names[j]]
            if both: sys.exit("path shared by %s and %s: %s" % (names[i], names[j], sorted(both)))
    print("no game path shared by two packages")
    if not a.without_report:
        print("Report a bug: report_mod.dll in the Slots Loader's package, no key, the address only in its config.json")

if __name__ == "__main__":
    main()
