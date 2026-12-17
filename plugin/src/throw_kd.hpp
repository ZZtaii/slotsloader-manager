// SF6 Slots — native plugin: Options' "Throw Knockdown" row and the Custom Room's "Test Room" (throw_kd.cpp; the rules and what was
// measured: throw_kd_logic.hpp).
#pragma once

#include "slots.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace slots::throwkd {

// "Throw Knockdown": the frames taken off the neutral throw's knockdown offline, 0 (Off) .. 30. At start and at each change
// (nsfw_option.cpp), game thread. Applied from the next frame.
void set_frames(int n);
// "Throw Knockdown Online": the frames a Custom Room this player creates gives its Test Room / Training Test Room slots, 0 (Off)
// .. 30 (default 10). At start and at each change (nsfw_option.cpp); read when a room is created or its settings are saved.
void set_frames_online(int n);
// "Throw Protection" / "Throw Protection Online": the frames a fighter getting free cannot be thrown, 0 (Game: the game's own)
// .. 15. At start and at each change (nsfw_option.cpp); the online one read when a room is created or its settings are saved.
void set_prot(int p);
void set_prot_online(int p);
// "Throw Distance" / "Throw Distance Online": how much further the neutral throw sends its victim, cm, 0 (Game) .. 100 by 5.
void set_dist(int cm);
void set_dist_online(int cm);
// Options' "Parry Drive Rush Specials Online" (0 Game, 1 Blocked): the raw Drive Rush bit a Custom Room this player creates gives
// its marked slots (raw_dr.cpp applies it). At start and at each change (nsfw_option.cpp), game thread.
void set_raw_dr_online(int r);
// Every LateUpdateBehavior (main.cpp's frame list): its own gate. With the row Off and nothing of ours patched, one number read
// (and, once the Test Room part is ready, gBattle.Setting.IsOnline: an online battle may be a Test Room).
void frame();
// The Test Room's hooks (the room settings screen, its save, the room's ticket, room settings changes, the lobby's table): once,
// from the plugin's first hooks (main.cpp). Any type, field or method not found: none installed, said once.
void install_hooks();
// Replay Outfits (replay_outfits.cpp), on the thread the game calls it on: an online match just ended, its replay's key and game
// mode (a live Test Room battle's key is kept with its N in throw_kd_matches.json, for its replay)
void match_ended(const std::string& key, int mode);
// Replay Outfits: a replay's description was set up, its key ("" at every setup first: no replay known yet). A Test Room match's
// replay is patched with its N.
void replay_started(const std::string& key);

// For raw_dr.cpp (game thread), the battle's reads this file already makes, at the offsets it checked:
// a fighter's (cPlayer) actions of that id in its own character bank, every style (mpActParam.ActionPart._Engine.mResource[1].
// StyleDict -> ActionList), each once; empty with `why` when not read (nothing of this file's own state changes then)
std::vector<Obj*> bank_actions(Obj* player, uint32_t action, std::string& why);
// a fighter's action engine (mpActParam.ActionPart._Engine; nullptr when not there)
Obj* action_engine(Obj* player);
// "Ryu, fighter 1" (cPlayer.pl_type and the fighters' English names)
std::string fighter_name(Obj* player);
// an enum's or an integer's size in bytes (0: not an integer)
int int_size_of(TD* td);

}  // namespace slots::throwkd
