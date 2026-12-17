// SF6 OVERDRIVE MANAGER -- installed mods removed the way a Mac removes a file: at once, with an Undo, and into the Recycle Bin
// (never a silent permanent delete).
//
// A removed mod is first only moved (a rename on the game's own drive, so instant) to <game>\SF6_Manager_removed\<n>\<name>, a
// folder no loader reads: the game does not see it any more, and "Undo" puts it back exactly where it was. The removal is made
// final by mods_recycle (the undo banner ended, the page left, the window closed): each held mod goes back to its place and is
// handed to the Recycle Bin from there, so the Bin's "Restore" puts it where it was. If Windows cannot recycle it (too big for
// the Bin, a policy), Windows' own question is asked; a mod that is not recycled stays installed. What a crash or a power cut left
// in the holding folder goes to the Bin at the next start (mods_recycle_leftovers).
//
// Tests: SF6_MANAGER_FAKE_BIN=<folder> -> mods go there (renamed) instead of the real Recycle Bin.
#pragma once

#include <string>
#include <vector>

struct HeldMod {
    std::wstring orig;   // where it was (full path)
    std::wstring held;   // where it is now
};

// orig (a folder or a file of the game's folders) moved into the holding folder. false: it is in use (a file open in it) or
// cannot be moved; `why` holds Windows' words and nothing changed.
bool mod_hold(const std::wstring& game_dir, const std::wstring& orig, HeldMod& out, std::string& why);
// Put back where it was. false: that name is taken now, or its folder is gone; `why` says which.
bool mod_unhold(const HeldMod& h, std::string& why);
// Final: the held mods into the Recycle Bin. Those that could not go are put back (stay installed): returned in `kept`.
// hwnd: Windows' own question's owner (may be null).
void mods_recycle(void* hwnd, const std::wstring& game_dir, const std::vector<HeldMod>& items, std::vector<HeldMod>& kept);
// What an earlier session left in the holding folder: recycled. Returns how many mods went.
int mods_recycle_leftovers(void* hwnd, const std::wstring& game_dir);
// Any paths (files or folders) handed to the Recycle Bin at once, as mods_recycle does it (SF6_MANAGER_FAKE_BIN in tests; Windows'
// own question when the Bin cannot take one). Returns those that are gone from where they were (Uninstall, uninstall.hpp)
std::vector<std::wstring> recycle_paths_now(void* hwnd, const std::vector<std::wstring>& paths);
// A mod's name as a player reads it: no archive extension, no Nexus "-1591-1-0-17099..." tail
std::wstring mod_clean_name(const std::wstring& file_name);
