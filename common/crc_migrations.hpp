// Scene, prefab and user files: types whose signature a game update changed while their fields stayed the same.
// A mod file made before the update is refused by the game (an outfit that never finishes loading, a stage that does
// not load). Each row is rewritten only from its old signature to its current one (patch.hpp migrate_rsz_crcs), and
// only when a game file (proof) confirms the game uses the current one; from the Slotsloader Manager's PakModFixes.cs.
// Shared by the costume loader (mod files, replacements it builds on) and the stage loader (stage mods' files).
#pragma once
#include <cstdint>
#include <exception>
#include <string_view>
#include <utility>
#include <vector>
#include "pak.hpp"
#include "patch.hpp"

struct CrcMigrationRow { CrcMigration m; const char* name; const char* proof[3]; };
inline const CrcMigrationRow CRC_MIGRATIONS[] = {
    // 17 Dec 2026 game update (Steam build 26450656): every game file that holds one of these types (2,884 scenes,
    // prefabs and user files) reads end to end with the layout of the REasy dump of 8 Nov 2026, with the current signature.
    {{0x3F832FE5, 0x893E9FE8, 0xCC9959AF}, "app.battle.assets.FighterVisualHolder.SettingData",
     {"natives/stm/product/charparam/esf/esf000/esfcmn000.scn.20",
      "natives/stm/product/charparam/wnf/npc008/wnf008v00.scn.20",
      "natives/stm/product/charparam/wnf/npc202/wnf202v21.scn.20"}},
    {{0xC413D9AC, 0xCABE6DEF, 0x5F13DAA9}, "app.battle.assets.PartsContainer",
     {"natives/stm/product/charparam/gmnp/gmnp003/battle_ud/gmnp003v00_model_parts.user.2",
      "natives/stm/product/charparam/wtf/wtf018/battle_ud/wtf018v00_model_parts.user.2",
      "natives/stm/product/charparam/wnf/npc650/wnf650v00.scn.20"}},
    {{0x7B5E12C1, 0x78DAECB8, 0xBE765A4D}, "app.PlayerBehavior",
     {"natives/stm/product/charparam/gmnp/gmnp005/prefab/gmnp005v00.pfb.17",
      "natives/stm/product/charparam/gmnp/gmnp017/prefab/gmnp017v00.pfb.17",
      "natives/stm/product/charparam/esf/esf033/prefab/esf033v00.pfb.17"}},
    {{0x833D12F9, 0xE0F1B24B, 0xE1F72E6E}, "app.worldtour.WTNpcVisualAttachedData",
     {"natives/stm/product/model/npc/prefab/npc5 c/npc5196_00.pfb.17",
      "natives/stm/product/model/npc/prefab/npc5 c/npc5544_00.pfb.17",
      "natives/stm/product/model/npc/prefab/npc8 f/npc8068_00.pfb.17"}},
    {{0x019A4058, 0x6ABFC452, 0x41AB49E4}, "app.worldtour.WTAttachmentController",
     {"natives/stm/product/charparam/attachment/lhand_atc030/lhand_atc030.pfb.17",
      "natives/stm/product/charparam/attachment/rhand_atc021/rhand_atc021.pfb.17",
      "natives/stm/product/event/cutscene/cs01/cs01_0002_011/event/eventscene.scn.20"}},
};

// Which rows the game confirms: the first proof the game's paks hold must show the type, every instance current.
// Returns the confirmed rows as a bit mask (row order), for fingerprints and rules tags.
inline uint32_t confirm_crc_migrations(PakReader& base_pak, std::vector<CrcMigration>& confirmed,
                                       std::vector<CrcMigration>& unconfirmed) {
    confirmed.clear(); unconfirmed.clear();
    uint32_t mask = 0, bit = 1;
    for (auto& row : CRC_MIGRATIONS) {
        bool ok = false;
        for (const char* proof : row.proof) {
            auto* e = base_pak.find(pak_path_hash(std::string_view(proof)));
            if (!e) continue;   // not in the game, or a replacement turned it off
            std::vector<std::pair<uint32_t, uint32_t>> crcs;
            try { if (!rsz_type_crcs(base_pak.read(*e), crcs)) continue; }
            catch (const std::exception&) { continue; }
            bool seen = false, current = true;
            for (auto& [t, c] : crcs) if (t == row.m.type) { seen = true; if (c != row.m.current) current = false; }
            if (!seen) continue;
            ok = current;
            break;
        }
        if (ok) { confirmed.push_back(row.m); mask |= bit; }
        else unconfirmed.push_back(row.m);
        bit <<= 1;
    }
    return mask;
}

inline const char* crc_migration_name(uint32_t type) {
    for (auto& row : CRC_MIGRATIONS) if (row.m.type == type) return row.name;
    return nullptr;
}
