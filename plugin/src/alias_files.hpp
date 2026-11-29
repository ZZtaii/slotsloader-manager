// SF6 Slots — whose files a slot worn by the alias rides on. Pure logic, no game access (plugin/tests).
//
// The alias asks for a slot's files next to its carrier's, of the flow map that asks for the carrier's (costumes.cpp,
// on_carrier_load: BattleFlowMap.requestNotManagedFighterAssetLoad, which hands the paths to that flow map's own
// FlowMapBase.requestLoadAssets: the flow map holds them and lets them go when it ends). Those files count for the
// fighters THAT flow map builds:
//   - online, a battle whose fighters come through not managed requests is a spectated match (app.battle.SpectateFlowMap:
//     onSpectateReadyStart and ReloadBattleAsset ask for every fighter that way, game mode 25, 28/11/2026 Wael's Ken in
//     the Battle Hub); until 29/11/2026 only managed files counted online, so the slot was dressed when its files were asked
//     for and taken off again when the fighters were built. A Custom Room's training area also asks that way, but of its
//     own flow map, not the online match's (the files the game unloads while the match loads, 23/10): never counted for it.
//   - a new flow map asks for its own files even when another one asked before: the other one's are let go with it (a
//     spectated match's flow map ends without unloading its fighters), and a fighter built on files no one holds any
//     more is an invisible fighter.
#pragma once

#include <vector>

namespace slots::alias_files {

// The slot's files asked for next to a carrier's, not unloaded yet: by `map` (the flow map that asked), for one fighter
struct Extra { int slot, cls, n, carrier; const void* map; };

// How many of the fighter's requests of `slot` were made of `map` (a fighter per request: a mirror asks twice)
inline int asked_by(const std::vector<Extra>& ex, int slot, const void* map) {
    int n = 0;
    for (auto& x : ex) n += x.slot == slot && x.map == map;
    return n;
}

// The slot's files are held for the fighters `map` builds now. `managed`: managed files of the slot count for these
// fighters (the caller's rule: this match's, or the last match's for a rematch). Online: those, or the slot's files asked
// for of this very flow map. Offline: those, or any asked for next to a carrier's (the rule since 22/10).
inline bool held_for_build(bool online, bool managed, const std::vector<Extra>& ex, int slot, const void* map) {
    if (managed) return true;
    if (online) return map && asked_by(ex, slot, map) > 0;
    for (auto& x : ex) if (x.slot == slot) return true;
    return false;
}

// The request to give back when `map` unloads the carrier `carrier`: the newest one that flow map made, else the newest
// one of that carrier (the bookkeeping until 29/11/2026); -1 none
inline int unload_pick(const std::vector<Extra>& ex, int carrier, const void* map) {
    for (int i = static_cast<int>(ex.size()) - 1; i >= 0; --i)
        if (ex[i].carrier == carrier && ex[i].map == map) return i;
    for (int i = static_cast<int>(ex.size()) - 1; i >= 0; --i)
        if (ex[i].carrier == carrier) return i;
    return -1;
}

}  // namespace slots::alias_files
