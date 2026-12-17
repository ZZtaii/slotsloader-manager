// SF6 Slots — native plugin: Options' "Throw Knockdown" row (nsfw_option.cpp, settings.json "throw_kd"; Wael 14-15/12) and the
// Custom Room's "Test Room" (Wael's goal): the neutral throw knocks down for N frames less in offline Training and Versus, and
// online in a Custom Room slot its creator made a Test Room, with the N of the creator's "Throw Knockdown Online" row (the
// room's, never the player's).
// The rules, what was measured in game, the shortening and the room's marker: throw_kd_logic.hpp.
//
// The battle side: game thread only (main.cpp's frame list, LateUpdateBehavior). Each frame with the row On, a row of ours
// patched, or an online battle while the Test Room part is ready: a few raw reads at the offsets the type database gave
// (gBattle.Config._GameMode, gBattle.Setting.IsOnline, gBattle.Player.mcPlayer and each cPlayer's mpHitDataAdrs: the dictionary's
// address, only compared at that point); online, the Custom Room's MatchEstablishInfo, its booth and the room's marker. Then:
//   - wanted (throw_kd_logic.hpp's frames_wanted()), for a fighter whose dictionary is new since its last patch: its NEUTRAL
//     throw's release hit ids (Wael 15/12: that throw only), read in its character bank (mpActParam.ActionPart._Engine.
//     mResource[1], each style of StyleDict): its attempt action (cPlayer.pl_type's THROW row in tlr::kMoves), the catch actions
//     its BranchKeys of Type 36 lead to, the walk on from them (walk_throw: any BranchKey into 700..799, never back through the
//     attempt), each reached action's CharacterAsset.LockKey of Type 2 (its Param02); then every row (param[] and common[]) of
//     mpHitDataAdrs[id]: its MoveTime / DownTime kept once by the row's address (a row both fighters share keeps its first), the
//     row held (add_ref: never freed under us), the shortened values written. One log line per fighter (the attempt, the catch
//     actions, the hit ids, the values); a fighter without a THROW row or a catch branch: one line, nothing patched. Hit data
//     not all there yet (a battle being loaded): looked at again every kRetryEvery frames, kRetries times at most, then what was
//     found is patched. Every kVerifyEvery frames each patched fighter's first release id is looked up again: a table that is another
//     object now (its hit data loaded again into the same dictionary) is patched again.
//   - not wanted (the row Off, no battle, another game mode, an online battle that is not a Test Room): every row of ours given
//     the game's values back, the holds released. The same when N changes (then patched again from the game's values), and for
//     one fighter when its dictionary changes (the rows the other fighter holds stay).
// A type, field or layout not as measured on 14-15/12 (a game update?), or an exception: everything given back, off until the
// game restarts, said once in the log.
//
// The Test Room side (hooks, installed once by install_hooks(); each one reads one flag and does nothing while the part is not
// ready; every type, field and method below is found by name once, any one missing: the part off, said once):
//   - app.CustomRoomCreateParam.InitControl / BeforeShowObject / SetDefaultSetting (post): the Create Room screen (no room yet):
//     each Battle Slot row (ModeGroup.<CabinetA..D>, an app.UIPartsSpin whose GetChild(0) is an app.UIPartsTextList) holding
//     exactly the game's 3 values gets a 4th, "Test Room" (its _textList) worth One on One (its ModeGroup.SpinData list gets 1).
//   - View Room Settings (the master's "Change Room Settings", the same screen inside a room; Wael 15/12): the game builds its
//     rows and sets their indexes inside those calls (measured: SetMessageList with 3 values, then SetFocusIndex), so our values
//     go in while it builds them (CustomRoomCreateParam+ModeGroup.ChangePattern post, SetSingleSetting pre) and, during the
//     screen's opening only, the setting the rows are set from (SetSingleSetting's, and the screen's OverrideSetting) shows the
//     room's marked slots as Test Room / Training Test Room (throw_kd_logic.hpp's view_index; the game sets the row itself; each
//     setting given back after). Inside a room only (CustomRoomManager.RoomInfo): Create Room keeps its own path above, untouched.
//   - GetCreateSetting(DefaultSetting) (post): the setting the game saves never holds our index 3: a slot on it is saved as One
//     on One (0) and kept in settings.json's "test_room_slots" (written from frame(), on the game thread).
//   - app.network.api.HatoClientAPI.Api.Auth.PostCustomRoomTicket (pre), join_type 1 (a room created) only: each slot showing
//     the Test Room goes into setting.versus_rule.enable_versus_cabinet_idx and out of the training and extreme lists (sorted),
//     and other_settings_bit gets the marker (throw_kd_logic.hpp's room_marker: the slots, the creator's "Throw Knockdown
//     Online" row, 0..30; Off: N 0, the slots marked but nothing changed in their battles).
//   - app.network.rpc.CustomRoomSessionRpc.Room.RuleChangeReq (pre): the master saved Change Room Settings: the rows of View
//     Room Settings are read (a row on Test Room: One on One and marked; Training Test Room: Training and marked; a row the player
//     moved since the opening: unmarked; a row as the opening left it: the room's mark kept; the request's lists made to
//     agree); not read, the room's marked slots are kept in
//     OtherSettingsBit while each stays its kind (saved_marks / keep_marked); N, P, X and the raw DR bit from the master's Online
//     rows now.
//   - app.UIPartsCustomRoomSimpleTable.SetCabinetView (post): a booth the current room marks shows "Test Room" (a One on One) or
//     "Training Test Room" (a Training) in its table's Mode text (the lobby).
// The Training Test Room (Wael 15/12): a 5th value on the Create Room rows ("Training Test Room", worth Training: SpinData 3),
// saved as Training (2), put into the ticket's training list with its marker bit. A room's training area is offline Training
// (mode 2: a Training cabinet, or "Go to Solo Training" while seated at any cabinet): there, inside a room
// (CustomRoomManager.RoomInfo), the room's N replaces the player's row when the cabinet sat at (CustomRoomManager.
// GetSitBoothInfo / GetJoinBoothInfo: its CabinetType and BoothId) is marked, a One on One (a Test Room's solo training) or a
// Training (a Training Test Room); the seat not read: when any cabinet of the room is marked. Anywhere else in a room (Wael
// 15/12: the player's offline rows never apply inside a room) 0 / 0 / 0, the game's own (room_training_values). Decided once per
// battle (and every 60 frames), told once.
// The input handshake (Wael's GO 15/12, handshake.cpp / handshake_logic.hpp): online, a Test Room's values (all four parts) apply
// only once both players' mods have sent their pattern on round 1's READY and both patterns are seen in the inputs the game
// simulated; decided once per match at READY frame 150, before FIGHT; else nothing of the room for the whole match.
// Replays (Wael 15/12): when a match played in a Test Room ends, Replay Outfits' journal (replay_outfits.cpp, CreateSaveData)
// hands its key here (match_ended): kept with its N in throw_kd_matches.json (the last 200). A replay's description set up
// (setupDesc) hands its key (replay_started): a replay of such a match (mode 24) is patched with that N, like a live battle.
// A player without the mod only ever sees a One on One or Training slot: nothing in the room's data is out of the game's range.
// Throw Protection (Wael 15/12, the rows "Throw Protection" / "Throw Protection Online", the marker's bits 28..31): on WAKE-UP only
// (Wael after his test: blockstun, hitstun, parries and jump-guard landings keep the game's own). A hook on nBattle.cPlayer.
// act_st_set, inside the battle's simulation (so every frame an online rollback runs again runs it the same way): pre,
// catch_muteki before the call; post, when the call left the GETUP state (act_st_old = nBattle.ACT_ST.ID GETUP) and wrote the
// game's 2 (its free transition), P + 1 is written instead (throw_kd_logic.hpp's protection_write: the game's 2 there gives 1
// protected frame, measured 15/12, so P + 1 gives P). Wael's log of 7be175f showed every wake-up going through act_st_set, never
// through act_getup's own end. P in force (g_tp) is decided each frame by the same gates as the knockdown (protection_wanted); 0:
// one flag read per call. Wake-ups counted per fighter, told when the battle ends.
// Parry Drive Rush Specials (Wael 15/12, the rows "Parry Drive Rush Specials" / "... Online", the marker's bit 15): decided here by the
// same gates (step), applied by raw_dr.cpp (a data change made before the fight, given back at its end).
// Throw Distance (Wael 15/12, the rows "Throw Distance" / "Throw Distance Online", the marker's bits 8..13: throw_kd_logic.hpp):
// a hook on nBattle.cPlayer.setDamageInfo (the hit check of the release frame), the victim `this`, its HIT_DT one of the
// thrower's neutral release rows (collected with the knockdown's, even with the knockdown Off): a flight (MoveTime 2+) gets X
// more destination (damage_info.dest.x), any other release moves the victim X away at once (pos / start_pos / act_root.x), the
// game's pl_range_ck_imm correcting it at the wall, the thrower moved back by what the wall refused (wall_split), unless the
// game's own correction already moved it. Pushes counted per fighter, each told, a count when the battle ends.
// An extended flight against the wall (Wael's corner tests of f5ba26b and f5e69a4: our X lost, the thrower never moved): the
// screen check does not hold a thrown victim while it flies (most likely: pl_range_ck returns at once while scr_hosei_time > 0,
// which NO_SCROLL_PUSH keeps up, PC1's q41; a recorded release went 765.0 -> 800.1, past the 765 wall), the game puts it back
// later, in another state, alone. So the split is decided at the release, from where the flight would end: the flight carries
// X (dest.x + flight_carry: exactly X of travel, to dest.x's whole cm) when all of it ends before the stage wall (the camera's
// scr_limit -+ Consts.PL_BODY_RANGE), else the flight stays the game's
// and the thrower moves back by the whole X, then its own wall check (flight_split; the side is the game's RL_DIR rule,
// release_dir; all or nothing since the corner test of e152e31: a part carried into the room before the wall was taken back by the
// victim's own back rise, which at Game used that room). The thrower slides (Wael 15/12, like Ken's
// own drag): a hook on cPlayer.MoveAfter (move_player runs it player by player after the parallel Move4_4, both fighters moved)
// gives it give / (MoveTime - 1) on each flight frame, the remainder on the last, each share read from that frame's state alone
// (slide_share: X, the victim's damage_info dest.x / time, the row's MoveDest / MoveTime); a flight that is not an arc moves it
// at once at the release. Rollback-safe: nothing kept between frames. The rest of the throw (Wael's test of 909d4df: Ryu's own
// walk after the release, which the cornered victim's push box takes back at Game, ate 46 of the 100 cm): a hook on
// sPlayer.pl_body_range (once a frame after every MoveAfter) lets the game's push see the thrower where it would stand without our
// move until its throw's action ends (push_shift), so the gap ends the game's + X. A hook on cPlayer.pl_range_ck_body only reads
// (the check): each extended flight is told once, 30 frames after its landing, with what the game did to it.
#include "slots.hpp"
#include "throw_kd.hpp"
#include "throw_kd_logic.hpp"
#include "raw_dr.hpp"
#include "two_pc.hpp"
#include "handshake.hpp"
#include "raw_dr_logic.hpp"
#include "slots_ui.hpp"
#include "words.hpp"
#include "codecheck_rt.hpp"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace slots::throwkd {
namespace {

// Measured in game on 14/12 (the type database): where each field was. Looked up by name, then checked against these.
constexpr uint32_t kOffMcPlayer = 0x18;                              // nBattle.sPlayer.mcPlayer (nBattle.cPlayer[])
constexpr uint32_t kOffMode = 0x18;                                  // app.FBattleConfig._GameMode
constexpr uint32_t kOffActParam = 0x150, kOffHitData = 0x1A8;        // nBattle.cPlayer.mpActParam, .mpHitDataAdrs
constexpr uint32_t kOffResource = 0x20;                              // nAction.Engine.mResource (FAB[])
constexpr uint32_t kOffStyleDict = 0x10;                             // FAB.StyleDict (Dictionary<Int32, FAB.STYLE>)
constexpr uint32_t kOffActionList = 0x20;                            // FAB.STYLE.ActionList (Dictionary<UInt32, FAB.ACTION>)
constexpr uint32_t kOffKeys = 0x48;                                  // FAB.ACTION.Keys (List<List<via.fighter.ActionKey>>)
constexpr uint32_t kOffLockType = 0x28, kOffLockParam02 = 0x34;      // CharacterAsset.LockKey.Type, .Param02
constexpr uint32_t kOffParam = 0x10, kOffCommon = 0x18;              // nBattle.HIT_DT_TBL.param, .common (HIT_DT[])
constexpr uint32_t kOffMoveTime = 0x4C, kOffDownTime = 0x31;         // nBattle.HIT_DT.MoveTime, .DownTime (System.Byte)
constexpr int kBank = 1;                                             // mResource[1]: the character's own bank
constexpr uintptr_t kArrCount = 0x1C, kArrData = 0x20;               // a managed array: its length, its first element
constexpr uint32_t kRetryEvery = 30, kVerifyEvery = 60;
constexpr int kRetries = 20;                                         // 20 looks, 30 frames apart: 10 s of a battle's load

std::atomic<int> g_frames{-1};      // "Throw Knockdown": the row's value (-1: not read yet)
std::atomic<int> g_frames_online{-1};   // "Throw Knockdown Online": what a room this player creates gives (-1: not read yet)
std::atomic<int> g_prot{-1};            // "Throw Protection": 0 Game, 1..15 (-1: not read yet)
std::atomic<int> g_prot_online{-1};     // "Throw Protection Online": what a room this player creates gives (-1: not read yet)
std::atomic<int> g_tp{0};               // the protection in force now (0: the game's own); read by the simulation's hooks
std::atomic<int> g_dist_row{-1};        // "Throw Distance": 0 Game, 5..200 cm (-1: not read yet)
std::atomic<int> g_dist_online{-1};     // "Throw Distance Online": what a room this player creates gives (-1: not read yet)
std::atomic<int> g_dist{0};             // the distance in force now (0: the game's own); read by the simulation's hook
std::atomic<int> g_rdr_online{-1};      // "Parry Drive Rush Specials Online": what a room this player creates gives, 0 / 1 (-1: not read yet)
std::atomic<bool> g_off{false};     // off until the game restarts (the Test Room hooks read it too)
std::string g_bad;                  // the first thing found not as measured (off at the end of the step)
int g_n = 0;                        // the value the rows were patched with

// A row of ours: the game's values, ours, and the fighters (bit 0 P1, bit 1 P2) whose throws use it
struct Rec { Obj* row; uint8_t* mt; uint8_t* dn; Kd orig, now; uint8_t holders; };
std::vector<Rec> g_recs;

struct Side {
    uintptr_t dict = 0;             // the mpHitDataAdrs looked at (compared only)
    bool done = false;              // patched, or given up, for that dictionary
    int tries = 0;
    uint32_t next = 0;              // the frame of the next look
    bool said_wait = false;
    int32_t first_id = -1;          // the verify: a release id and its table when patched
    uintptr_t first_tbl = 0;
};
Side g_side[2];
uint32_t g_verify_next = 0;
// Each side's neutral release rows (HIT_DT objects), for Throw Distance's hook (it compares them, never reads them)
constexpr int kMaxRelRows = 64;
std::atomic<uintptr_t> g_rel_rows[2][kMaxRelRows];
std::atomic<int> g_rel_count[2];
void clear_release_rows(int side) { g_rel_count[side].store(0); }
void set_release_rows(int side, const std::vector<uintptr_t>& rows) {
    g_rel_count[side].store(0);
    const int n = static_cast<int>(std::min<size_t>(rows.size(), kMaxRelRows));
    for (int k = 0; k < n; ++k) g_rel_rows[side][k].store(rows[static_cast<size_t>(k)]);
    g_rel_count[side].store(n);
}
// The side whose neutral release rows hold this HIT_DT, -1: none
int release_side(uintptr_t dt) {
    for (int sd = 0; sd < 2; ++sd) {
        const int n = g_rel_count[sd].load(std::memory_order_relaxed);
        for (int k = 0; k < n; ++k) if (g_rel_rows[sd][k].load(std::memory_order_relaxed) == dt) return sd;
    }
    return -1;
}
bool holds_row(int side, uintptr_t dt) {
    const int n = g_rel_count[side].load(std::memory_order_relaxed);
    for (int k = 0; k < n; ++k) if (g_rel_rows[side][k].load(std::memory_order_relaxed) == dt) return true;
    return false;
}
std::atomic<uintptr_t> g_fighter[2];         // the battle's two fighters (set each frame by step)
// The thrower's side of the release row `dt` the fighter `v` takes: its opponent's, when the opponent's rows hold it (a mirror match
// shares one character's rows: release_side alone names P1 for both throwers); a fighter not one of the two: the side holding it;
// -1: not a neutral release row
int thrower_side(uintptr_t v, uintptr_t dt) {
    if (!dt) return -1;
    const int vs = v == g_fighter[0].load(std::memory_order_relaxed) ? 0 : v == g_fighter[1].load(std::memory_order_relaxed) ? 1 : 2;
    if (vs <= 1) return holds_row(1 - vs, dt) ? 1 - vs : -1;
    return release_side(dt);
}

struct Types {
    bool tried = false, ok = false;
    TD* cplayer = nullptr;
    TD* hit_tbl = nullptr;
    TD* hit_dt = nullptr;
    TD* lock_key = nullptr;
    TD* branch_key = nullptr;
    API::Field* gb_player = nullptr;    // gBattle's statics
    API::Field* gb_config = nullptr;
    API::Field* gb_setting = nullptr;
    uintptr_t slot_player = 0, slot_config = 0, slot_setting = 0;   // their storage (asked until the game made it)
    uint32_t o_mcplayer = 0, o_mode = 0, o_online = 0, o_hitdata = 0;
    API::Field* f_actparam = nullptr;
    API::Field* f_pltype = nullptr;     // cPlayer.pl_type: the fighter (tlr::kMoves' fighter id)
    int pltype_size = 0;
    API::Field* f_param = nullptr;
    API::Field* f_common = nullptr;
    API::Field* f_mt = nullptr;
    API::Field* f_dn = nullptr;
    API::Field* f_ltype = nullptr;
    API::Field* f_lp02 = nullptr;
    int ltype_size = 0;                 // LockKey.Type's bytes (an enum: its underlying integer)
    API::Field* f_baction = nullptr;    // CharacterAsset.BranchKey.Action (the target action), .Type (for the log's check)
    API::Field* f_btype = nullptr;
    int baction_size = 0, btype_size = 0;
    Method* arr_len = nullptr;          // System.Array.get_Length, GetValue(System.Int32)
    Method* arr_get = nullptr;
    uintptr_t mc_checked = 0;           // the mcPlayer array whose raw layout was checked against System.Array's methods
} T;

std::string strf(const char* f, ...) {
    char buf[512];
    va_list a;
    va_start(a, f);
    const int n = vsnprintf(buf, sizeof buf, f, a);
    va_end(a);
    return std::string(buf, n > 0 ? std::min<size_t>(static_cast<size_t>(n), sizeof buf - 1) : 0);
}
void bad(const std::string& why) { if (g_bad.empty()) g_bad = why; }

template <class V> V rd(uintptr_t a) { V v; std::memcpy(&v, reinterpret_cast<const void*>(a), sizeof v); return v; }

std::string td_name(TD* td) { return td ? td->get_full_name() : std::string("?"); }

// A field by name, where it was measured (expect 0: no offset measured), of that type (nullptr: any); nullptr (and bad())
// when missing or not as measured
API::Field* need(TD* td, const char* name, uint32_t expect, const char* type = nullptr) {
    API::Field* f = td ? field_of(td, name) : nullptr;
    if (!f) { bad(td_name(td) + "." + name + " missing"); return nullptr; }
    const uint32_t at = f->get_offset_from_base();
    if (expect && at != expect) { bad(strf("%s.%s at +0x%X, measured at +0x%X", td_name(td).c_str(), name, at, expect)); return nullptr; }
    if (type && td_name(f->get_type()) != type) {
        bad(strf("%s.%s is a %s, measured a %s", td_name(td).c_str(), name, td_name(f->get_type()).c_str(), type));
        return nullptr;
    }
    return f;
}
// The same for the types met in the data (FAB, its STYLE and ACTION, the Engine): once per type
API::Field* field_at(TD* td, const char* name, uint32_t expect) {
    static std::map<std::pair<TD*, std::string>, API::Field*> seen;
    const auto key = std::make_pair(td, std::string(name));
    if (auto it = seen.find(key); it != seen.end()) {
        if (!it->second) bad(td_name(td) + "." + name + " not as measured");
        return it->second;
    }
    API::Field* f = need(td, name, expect);
    seen[key] = f;
    return f;
}

// An enum's or an integer's size in bytes (0: not an integer)
int int_size(TD* td) {
    if (!td) return 0;
    TD* u = td;
    if (td->is_enum())
        if (API::Field* v = td->find_field("value__"); v && v->get_type()) u = v->get_type();
    const std::string n = td_name(u);
    if (n == "System.Int32" || n == "System.UInt32") return 4;
    if (n == "System.Int16" || n == "System.UInt16") return 2;
    if (n == "System.Byte" || n == "System.SByte") return 1;
    if (u->is_valuetype() && td->is_enum()) {         // an enum the type database gives no value__ for: its own size
        const uint32_t vs = u->get_valuetype_size();
        if (vs == 1 || vs == 2 || vs == 4) return static_cast<int>(vs);
    }
    return 0;
}

bool types() {
    if (T.tried) return T.ok;
    T.tried = true;
    auto* tdb = api().tdb();
    TD* gb = tdb->find_type("gBattle");
    TD* sp = tdb->find_type("nBattle.sPlayer");
    TD* cfg = tdb->find_type("app.FBattleConfig");
    TD* set = tdb->find_type("app.BattleSetting");
    TD* arr = tdb->find_type("System.Array");
    T.cplayer = tdb->find_type("nBattle.cPlayer");
    T.hit_tbl = tdb->find_type("nBattle.HIT_DT_TBL");
    T.hit_dt = tdb->find_type("nBattle.HIT_DT");
    T.lock_key = tdb->find_type("CharacterAsset.LockKey");
    T.branch_key = tdb->find_type("CharacterAsset.BranchKey");
    if (!gb || !sp || !cfg || !set || !arr || !T.cplayer || !T.hit_tbl || !T.hit_dt || !T.lock_key || !T.branch_key) {
        bad(strf("a type is missing (gBattle %d, nBattle.sPlayer %d, app.FBattleConfig %d, app.BattleSetting %d, System.Array %d, "
                 "nBattle.cPlayer %d, nBattle.HIT_DT_TBL %d, nBattle.HIT_DT %d, CharacterAsset.LockKey %d, CharacterAsset.BranchKey %d)",
                 gb != nullptr, sp != nullptr, cfg != nullptr, set != nullptr, arr != nullptr, T.cplayer != nullptr, T.hit_tbl != nullptr,
                 T.hit_dt != nullptr, T.lock_key != nullptr, T.branch_key != nullptr));
        return false;
    }
    // the rows are written in place and held: objects, never copies of a struct
    for (TD* t : { T.cplayer, T.hit_tbl, T.hit_dt, T.lock_key, T.branch_key })
        if (t->is_valuetype()) bad(td_name(t) + " is a value type, measured a class");
    T.gb_player = gb->find_field("Player");
    T.gb_config = gb->find_field("Config");
    T.gb_setting = gb->find_field("Setting");
    if (!T.gb_player || !T.gb_config || !T.gb_setting || !T.gb_player->is_static() || !T.gb_config->is_static() || !T.gb_setting->is_static())
        bad("gBattle.Player / Config / Setting not statics");
    API::Field* f_mc = need(sp, "mcPlayer", kOffMcPlayer);
    API::Field* f_mode = need(cfg, "_GameMode", kOffMode);
    API::Field* f_online = need(set, "IsOnline", 0);
    if (f_mode && int_size(f_mode->get_type()) != 4) bad("app.FBattleConfig._GameMode is a " + td_name(f_mode->get_type()) + ", measured an Int32");
    if (f_online && td_name(f_online->get_type()) != "System.Boolean" && int_size(f_online->get_type()) != 1)
        bad("app.BattleSetting.IsOnline is a " + td_name(f_online->get_type()) + ", not a Boolean");
    API::Field* f_hit = need(T.cplayer, "mpHitDataAdrs", kOffHitData);
    T.f_actparam = need(T.cplayer, "mpActParam", kOffActParam);
    T.f_pltype = need(T.cplayer, "pl_type", 0);
    T.pltype_size = T.f_pltype ? int_size(T.f_pltype->get_type()) : 0;
    if (T.f_pltype && !T.pltype_size) bad("nBattle.cPlayer.pl_type is a " + td_name(T.f_pltype->get_type()) + ", not an integer");
    T.f_param = need(T.hit_tbl, "param", kOffParam);
    T.f_common = need(T.hit_tbl, "common", kOffCommon);
    T.f_mt = need(T.hit_dt, "MoveTime", kOffMoveTime, "System.Byte");
    T.f_dn = need(T.hit_dt, "DownTime", kOffDownTime, "System.Byte");
    T.f_ltype = need(T.lock_key, "Type", kOffLockType);
    T.f_lp02 = need(T.lock_key, "Param02", kOffLockParam02, "System.Int32");
    T.ltype_size = T.f_ltype ? int_size(T.f_ltype->get_type()) : 0;
    if (T.f_ltype && !T.ltype_size) bad("CharacterAsset.LockKey.Type is a " + td_name(T.f_ltype->get_type()) + ", not an integer");
    T.f_baction = need(T.branch_key, "Action", 0);
    T.f_btype = need(T.branch_key, "Type", 0);
    T.baction_size = T.f_baction ? int_size(T.f_baction->get_type()) : 0;
    T.btype_size = T.f_btype ? int_size(T.f_btype->get_type()) : 0;
    if (T.f_baction && !T.baction_size) bad("CharacterAsset.BranchKey.Action is a " + td_name(T.f_baction->get_type()) + ", not an integer");
    if (T.f_btype && !T.btype_size) bad("CharacterAsset.BranchKey.Type is a " + td_name(T.f_btype->get_type()) + ", not an integer");
    T.arr_len = method_of(arr, "get_Length", 0);
    T.arr_get = method_of(arr, "GetValue(System.Int32)", 1);
    if (!T.arr_len || !T.arr_get) bad("System.Array.get_Length / GetValue missing");
    T.o_mcplayer = f_mc ? f_mc->get_offset_from_base() : 0;
    T.o_mode = f_mode ? f_mode->get_offset_from_base() : 0;
    T.o_online = f_online ? f_online->get_offset_from_base() : 0;
    T.o_hitdata = f_hit ? f_hit->get_offset_from_base() : 0;
    T.ok = g_bad.empty();
    if (T.ok)
        logf("throw kd: fields as measured on 14/12 (cPlayer.mpHitDataAdrs +0x%X, mpActParam +0x%X, HIT_DT_TBL.param +0x%X / common "
             "+0x%X, HIT_DT.MoveTime +0x%X / DownTime +0x%X, LockKey.Type +0x%X (%d bytes) / Param02 +0x%X, sPlayer.mcPlayer +0x%X, "
             "FBattleConfig._GameMode +0x%X, BattleSetting.IsOnline +0x%X; BranchKey.Action +0x%X (%d bytes) / Type +0x%X (%d bytes)): "
             "ready", T.o_hitdata, T.f_actparam->get_offset_from_base(), T.f_param->get_offset_from_base(), T.f_common->get_offset_from_base(),
             T.f_mt->get_offset_from_base(), T.f_dn->get_offset_from_base(), T.f_ltype->get_offset_from_base(), T.ltype_size,
             T.f_lp02->get_offset_from_base(), T.o_mcplayer, T.o_mode, T.o_online, T.f_baction->get_offset_from_base(), T.baction_size,
             T.f_btype->get_offset_from_base(), T.btype_size);
    return T.ok;
}

// ---- managed reads (each checked; nothing here throws inside the game) ----
struct Ref {
    void* p = nullptr;
    TD* td = nullptr;
    bool vt = false;                // p points at a struct inside another object
    Obj* obj() const { return vt ? nullptr : reinterpret_cast<Obj*>(p); }
};
Ref ref_of(Obj* o) { return alive(o) ? Ref{ o, o->get_type_definition(), false } : Ref{}; }
Ref sub(const Ref& r, API::Field* f) {
    if (!r.p || !r.td || !f) return {};
    void* raw = f->get_data_raw(r.p, r.vt);
    if (!raw) return {};
    TD* ft = f->get_type();
    if (ft && ft->is_valuetype()) return { raw, ft, true };
    return ref_of(*reinterpret_cast<Obj**>(raw));
}
Ref sub(const Ref& r, const char* name) { return sub(r, r.td ? field_of(r.td, name) : nullptr); }
Obj* obj_at(Obj* o, API::Field* f) { return sub(ref_of(o), f).obj(); }

int32_t arr_length(Obj* a) {
    if (!alive(a)) return -1;
    const Ret r = call(T.arr_len, a);
    return r.exception_thrown ? -1 : static_cast<int32_t>(r.dword);
}
Obj* arr_value(Obj* a, int32_t i) {
    const Ret r = call(T.arr_get, a, { arg_i32(i) });
    Obj* v = !r.exception_thrown && r.ptr ? reinterpret_cast<Obj*>(r.ptr) : nullptr;
    return alive(v) ? v : nullptr;
}

// A Dictionary's value for an Int32 / UInt32 key; nullptr when it does not hold it (ContainsKey first: never a throw in the game)
Obj* dict_get(Obj* d, uint32_t key) {
    if (!alive(d)) return nullptr;
    struct M { Method* has = nullptr; Method* get = nullptr; bool ok = false; };
    static std::map<TD*, M> cache;
    TD* td = d->get_type_definition();
    auto it = cache.find(td);
    if (it == cache.end()) {
        M m;
        m.has = method_of(td, "ContainsKey", 1);
        m.get = method_of(td, "get_Item", 1);
        TD* rt = m.get ? m.get->get_return_type() : nullptr;
        m.ok = m.has && m.get && !(rt && rt->is_valuetype());   // (a type not told: the values are checked one by one)
        it = cache.emplace(td, m).first;
    }
    if (!it->second.ok) { bad(td_name(td) + ": no ContainsKey / get_Item giving an object"); return nullptr; }
    const Ret r = call(it->second.has, d, { arg_i32(static_cast<int32_t>(key)) });
    if (r.exception_thrown || !r.byte) return nullptr;
    Obj* v = call_obj(it->second.get, d, { arg_i32(static_cast<int32_t>(key)) });
    return alive(v) ? v : nullptr;
}

// Every value of a Dictionary whose values are objects: its entries (boxed by System.Array.GetValue), the free ones skipped
std::vector<Obj*> dict_values(Obj* d) {
    std::vector<Obj*> out;
    if (!alive(d)) return out;
    Obj* ents = get_obj(d, "_entries");
    if (!ents) ents = get_obj(d, "entries");
    int32_t cnt = -1;
    if (!get_i32(d, "_count", cnt)) get_i32(d, "count", cnt);
    const int32_t len = arr_length(ents);
    if (cnt < 0 || len < 0) { bad(td_name(d->get_type_definition()) + ": its entries not where a Dictionary keeps them"); return out; }
    for (int32_t i = 0; i < cnt && i < len; ++i) {
        Obj* e = arr_value(ents, i);
        TD* et = e ? e->get_type_definition() : nullptr;
        if (!et) continue;
        API::Field* fv = field_of(et, "value");
        API::Field* fh = field_of(et, "hashCode");
        if (!fv || (fv->get_type() && fv->get_type()->is_valuetype())) { bad(td_name(et) + ": no value of an object"); return {}; }
        if (fh) {
            int32_t h = 0;
            std::memcpy(&h, fh->get_data_raw(e, false), sizeof h);
            if (h < 0) continue;                               // a free entry
        }
        Obj* v = *static_cast<Obj**>(fv->get_data_raw(e, false));
        if (alive(v)) out.push_back(v);
    }
    return out;
}

// A List's items (objects): get_Count / get_Item, the item type checked once per list type
template <class F> void each_item(Obj* list, F&& fn) {
    if (!alive(list)) return;
    static std::map<TD*, bool> objects;
    TD* td = list->get_type_definition();
    auto it = objects.find(td);
    if (it == objects.end()) {
        Method* gi = method_of(td, "get_Item", 1);
        TD* rt = gi ? gi->get_return_type() : nullptr;
        it = objects.emplace(td, gi && !(rt && rt->is_valuetype())).first;
    }
    if (!it->second) { bad(td_name(td) + ": its items are not objects"); return; }
    const int n = list_count(list);
    for (int i = 0; i < n && i < 4096; ++i)
        if (Obj* o = list_item(list, i); alive(o)) fn(o);
}

int64_t read_int(Obj* o, API::Field* f, int size) {
    const uint8_t* p = static_cast<const uint8_t*>(f->get_data_raw(o, false));
    if (!p) return -1;
    if (size == 1) return *p;
    if (size == 2) { int16_t v; std::memcpy(&v, p, 2); return v; }
    int32_t v; std::memcpy(&v, p, 4); return v;
}

// ---- the battle, read each frame: raw, at the type database's offsets ----
struct Battle {
    bool present = false;
    int mode = -1;
    bool online = false;
    uintptr_t pl[2] = {}, dict[2] = {};
};

uintptr_t static_slot(API::Field* f, uintptr_t& slot) {
    if (!slot) slot = reinterpret_cast<uintptr_t>(f->get_data_raw(nullptr, false));
    return slot ? rd<uintptr_t>(slot) : 0;
}

Battle read_battle() {
    Battle b;
    const uintptr_t cfg = static_slot(T.gb_config, T.slot_config);
    const uintptr_t set = static_slot(T.gb_setting, T.slot_setting);
    const uintptr_t sp = static_slot(T.gb_player, T.slot_player);
    if (cfg) b.mode = rd<int32_t>(cfg + T.o_mode);
    if (set) b.online = rd<uint8_t>(set + T.o_online) != 0;
    const uintptr_t mc = sp ? rd<uintptr_t>(sp + T.o_mcplayer) : 0;
    if (!cfg || !set || !mc) return b;
    if (mc != T.mc_checked) {                    // a new players' array: its raw layout against System.Array's own methods, once
        Obj* a = reinterpret_cast<Obj*>(mc);
        const int32_t n = arr_length(a);
        bool same = n >= 0 && n == rd<int32_t>(mc + kArrCount);
        for (int32_t i = 0; same && i < n && i < 8; ++i) {
            const Ret r = call(T.arr_get, a, { arg_i32(i) });
            const uintptr_t e = rd<uintptr_t>(mc + kArrData + 8 * static_cast<uintptr_t>(i));
            same = !r.exception_thrown && reinterpret_cast<uintptr_t>(r.ptr) == e;
            if (same && e) {
                TD* td = reinterpret_cast<Obj*>(e)->get_type_definition();
                same = td && (td == T.cplayer || td->is_derived_from(T.cplayer));
            }
        }
        if (!same) { bad("gBattle.Player.mcPlayer is not an array of nBattle.cPlayer laid out as measured"); return b; }
        T.mc_checked = mc;
    }
    if (rd<int32_t>(mc + kArrCount) < 2) return b;
    for (int i = 0; i < 2; ++i) {
        const uintptr_t p = rd<uintptr_t>(mc + kArrData + 8 * static_cast<uintptr_t>(i));
        if (!p) return b;
        b.pl[i] = p;
        b.dict[i] = rd<uintptr_t>(p + T.o_hitdata);
    }
    b.present = true;
    return b;
}

// ---- the rows ----
bool active() { return !g_recs.empty() || g_side[0].dict || g_side[1].dict; }

void write(Rec& r, Kd k) { *r.mt = k.mt; *r.dn = k.dn; r.now = k; }
// The game's values back, the hold released (the row is alive: we hold it)
void give_back(Rec& r) {
    if (!alive(r.row)) return;
    write(r, r.orig);
    r.row->release();
}
size_t give_back_all() {
    const size_t n = g_recs.size();
    for (Rec& r : g_recs) give_back(r);
    g_recs.clear();
    g_side[0] = Side{};
    g_side[1] = Side{};
    clear_release_rows(0);
    clear_release_rows(1);
    return n;
}
void put_back_all(const char* why) {
    const size_t n = give_back_all();
    if (n) logf("throw kd: %zu row(s) given back the game's values (%s)", n, why);
}
// One fighter's rows back (its dictionary changed; `why` follows "P1" in the log); the rows the other fighter holds stay ours
void put_back_side(int side, const char* why) {
    const uint8_t bit = static_cast<uint8_t>(1u << side);
    size_t back = 0, kept = 0;
    for (size_t i = 0; i < g_recs.size();) {
        Rec& r = g_recs[i];
        if (!(r.holders & bit)) { ++i; continue; }
        r.holders = static_cast<uint8_t>(r.holders & ~bit);
        if (r.holders) { ++kept; ++i; continue; }
        give_back(r);
        g_recs.erase(g_recs.begin() + static_cast<std::ptrdiff_t>(i));
        ++back;
    }
    if (back || kept) logf("throw kd: P%d%s: %zu row(s) given back the game's values, %zu kept (the other fighter uses them too)", side + 1, why, back, kept);
}

void go_off(const std::string& why) {
    if (g_off) return;
    g_off = true;
    g_tp.store(0);
    g_dist.store(0);
    size_t n = 0;
    try { n = give_back_all(); } catch (...) {}
    logf("throw kd: OFF until the game restarts: %s; %zu row(s) given back the game's values", why.c_str(), n);
    rawdr::off("the battle is no longer read (throw kd off)");    // (its fighters' actions are read through this file)
}

// What one fighter's patch changed, for its log line: each distinct "game's values -> ours" and how many rows
struct Change { Kd from, to; int rows; };
void patch_row(Obj* row, int side, int n, std::vector<Change>& ch) {
    const uint8_t bit = static_cast<uint8_t>(1u << side);
    Rec* r = nullptr;
    for (Rec& x : g_recs) if (x.row == row) { r = &x; break; }
    if (!r) {
        uint8_t* mt = static_cast<uint8_t*>(T.f_mt->get_data_raw(row, false));
        uint8_t* dn = static_cast<uint8_t*>(T.f_dn->get_data_raw(row, false));
        if (!mt || !dn) return;
        row->add_ref();
        g_recs.push_back(Rec{ row, mt, dn, Kd{ *mt, *dn }, Kd{ *mt, *dn }, 0 });
        r = &g_recs.back();
    }
    r->holders = static_cast<uint8_t>(r->holders | bit);
    write(*r, shorten(r->orig, n));
    for (Change& c : ch) if (c.from == r->orig && c.to == r->now) { ++c.rows; return; }
    ch.push_back(Change{ r->orig, r->now, 1 });
}

// The neutral throw of a fighter (cPlayer.pl_type), read in each style of its character bank (throw_kd_logic.hpp's walk_throw):
// its attempt action (tlr::kMoves' THROW row), the catch actions, what the walk reached from them, the release hit ids. `settled`:
// nothing will come of looking again (no THROW row, no catch branch, no release); otherwise `why` says what was not there yet.
struct Neutral {
    int attempt = -1;
    int styles = 0;
    bool attempt_found = false;
    bool settled = false;
    std::vector<uint32_t> catches, reached;
    std::vector<int32_t> ids;
    std::string why;
};
Neutral neutral_throw(Obj* pl, int fighter) {
    Neutral r;
    r.attempt = throw_attempt(fighter);
    if (r.attempt < 0) { r.settled = true; r.why = strf("no THROW row for fighter %d in the moves table", fighter); return r; }
    const Ref part = sub(sub(ref_of(pl), T.f_actparam), "ActionPart");
    Obj* eng = sub(part, "_Engine").obj();
    if (!eng) { r.why = "no mpActParam.ActionPart._Engine"; return r; }
    Obj* res = obj_at(eng, field_at(eng->get_type_definition(), "mResource", kOffResource));
    const int32_t banks = arr_length(res);
    Obj* fab = banks > kBank ? arr_value(res, kBank) : nullptr;
    if (!fab) { r.why = strf("no character bank (mResource: %d)", banks); return r; }
    Obj* sd = obj_at(fab, field_at(fab->get_type_definition(), "StyleDict", kOffStyleDict));
    auto add = [](auto& to, const auto& from) { for (const auto& v : from) if (std::find(to.begin(), to.end(), v) == to.end()) to.push_back(v); };
    for (Obj* style : dict_values(sd)) {
        ++r.styles;
        Obj* al = obj_at(style, field_at(style->get_type_definition(), "ActionList", kOffActionList));
        const ThrowWalk w = walk_throw(static_cast<uint32_t>(r.attempt), [&](uint32_t id, ThrowAction& out) {
            Obj* act = g_bad.empty() ? dict_get(al, id) : nullptr;
            if (!act) return false;
            Obj* keys = obj_at(act, field_at(act->get_type_definition(), "Keys", kOffKeys));
            each_item(keys, [&](Obj* frame_keys) {
                each_item(frame_keys, [&](Obj* key) {
                    TD* kt = key->get_type_definition();
                    if (!kt) return;
                    if (kt == T.lock_key || kt->is_derived_from(T.lock_key)) {
                        if (read_int(key, T.f_ltype, T.ltype_size) == kLockRelease)
                            out.releases.push_back(static_cast<int32_t>(read_int(key, T.f_lp02, 4)));
                    } else if (kt == T.branch_key || kt->is_derived_from(T.branch_key)) {
                        out.branches.push_back({ read_int(key, T.f_baction, T.baction_size), read_int(key, T.f_btype, T.btype_size) });
                    }
                });
            });
            return true;
        });
        if (!g_bad.empty()) return r;
        r.attempt_found = r.attempt_found || w.attempt_found;
        add(r.catches, w.catches);
        add(r.reached, w.reached);
        add(r.ids, w.hits);
    }
    std::sort(r.catches.begin(), r.catches.end());
    std::sort(r.reached.begin(), r.reached.end());
    std::sort(r.ids.begin(), r.ids.end());
    if (!r.styles) r.why = "no style in the character bank";
    else if (!r.attempt_found) r.why = strf("its attempt action %d is not in its bank", r.attempt);
    else if (r.catches.empty()) { r.settled = true; r.why = strf("its attempt action %d has no catch branch (BranchKey Type %d)", r.attempt, kCatchBranch); }
    else if (r.ids.empty()) { r.settled = true; r.why = "no release (LockKey Type 2) in its catch actions"; }
    return r;
}

int fighter_id(Obj* pl) { return static_cast<int>(read_int(pl, T.f_pltype, T.pltype_size)); }
std::string fighter_of(int id) {
    for (const auto& w : words::kFighterWords) if (w.fid == id) return strf("%s, fighter %d", w.english, id);
    return strf("fighter %d", id);
}
std::string ids_text(const std::vector<uint32_t>& v) {
    std::string s;
    for (uint32_t a : v) s += strf("%s%u", s.empty() ? "" : " ", a);
    return s.empty() ? std::string("none") : s;
}

void patch_side(int side, uintptr_t pl_addr, int n, int mode) {
    Side& s = g_side[side];
    ++s.tries;
    s.next = g_frame + kRetryEvery;
    Obj* pl = reinterpret_cast<Obj*>(pl_addr);
    Obj* dict = reinterpret_cast<Obj*>(s.dict);
    if (!alive(pl) || !alive(dict)) return;
    const int fid = fighter_id(pl);
    Neutral nt = neutral_throw(pl, fid);
    if (!g_bad.empty()) return;
    const std::string who = fighter_of(fid);
    if (nt.settled) {
        s.done = true;
        logf("throw kd: P%d (%s): nothing patched: %s", side + 1, who.c_str(), nt.why.c_str());
        return;
    }
    std::vector<std::pair<int32_t, Obj*>> tables;
    std::string missing;
    for (int32_t id : nt.ids) {
        Obj* t = dict_get(dict, static_cast<uint32_t>(id));
        TD* td = t ? t->get_type_definition() : nullptr;
        if (td && (td == T.hit_tbl || td->is_derived_from(T.hit_tbl))) tables.push_back({ id, t });
        else missing += strf("%s%d", missing.empty() ? "" : ", ", id);
    }
    if (!g_bad.empty()) return;
    if (!missing.empty() && nt.why.empty()) nt.why = "hit id(s) " + missing + " not in its hit data";
    const bool all = !nt.ids.empty() && tables.size() == nt.ids.size();
    if (!all && s.tries < kRetries) {
        if (!s.said_wait) logf("throw kd: P%d's neutral throw not all found yet (%s): looked at again every %u frames", side + 1, nt.why.c_str(), kRetryEvery);
        s.said_wait = true;
        return;
    }
    s.done = true;
    if (tables.empty()) {
        logf("throw kd: P%d (%s): nothing patched after %d look(s): %s", side + 1, who.c_str(), s.tries, nt.why.c_str());
        return;
    }
    std::vector<Change> ch;
    std::vector<uintptr_t> rel;                      // every release row (Throw Distance's hook compares them)
    for (const auto& tb : tables)
        for (API::Field* f : { T.f_param, T.f_common }) {
            Obj* arr = obj_at(tb.second, f);
            const int32_t len = arr_length(arr);
            for (int32_t i = 0; i < len && i < 1024; ++i) {
                Obj* row = arr_value(arr, i);
                TD* td = row ? row->get_type_definition() : nullptr;
                if (!td || (td != T.hit_dt && !td->is_derived_from(T.hit_dt))) continue;
                rel.push_back(reinterpret_cast<uintptr_t>(row));
                if (n > 0) patch_row(row, side, n, ch);   // (the knockdown Off: the rows only found, for the distance)
            }
        }
    set_release_rows(side, rel);
    s.first_id = tables.front().first;
    s.first_tbl = reinterpret_cast<uintptr_t>(tables.front().second);
    std::string list, vals;
    int rows = 0;
    for (const auto& tb : tables) list += strf("%s%d", list.empty() ? "" : ", ", tb.first);
    for (const Change& c : ch) {
        rows += c.rows;
        vals += strf("%s%d/%d -> %d/%d (knockdown %d -> %d F) x%d", vals.empty() ? "" : ", ", c.from.mt, c.from.dn, c.to.mt, c.to.dn,
                     knockdown_frames(c.from), knockdown_frames(c.to), c.rows);
    }
    logf("throw kd: P%d (%s) -%d F, game mode %d: neutral throw %d, catch action(s) %s, walked %s (%d style(s)); release hit id(s) %s; "
         "%zu table(s), %d row(s), MoveTime/DownTime %s%s%s", side + 1, who.c_str(), n, mode, nt.attempt, ids_text(nt.catches).c_str(),
         ids_text(nt.reached).c_str(), nt.styles, list.c_str(), tables.size(), n > 0 ? rows : static_cast<int>(rel.size()),
         n > 0 ? (vals.empty() ? "none" : vals.c_str()) : "left as the game has them (the knockdown Off; the rows watched for the distance)",
         all ? "" : "; not found: ", all ? "" : nt.why.c_str());
}

// Every kVerifyEvery frames: a patched fighter's first table still the one patched (its hit data not loaded again in place)
void verify() {
    if (g_frame < g_verify_next) return;
    g_verify_next = g_frame + kVerifyEvery;
    for (int i = 0; i < 2; ++i) {
        Side& s = g_side[i];
        if (!s.done || s.first_id < 0 || !s.dict) continue;
        Obj* t = dict_get(reinterpret_cast<Obj*>(s.dict), static_cast<uint32_t>(s.first_id));
        if (reinterpret_cast<uintptr_t>(t) == s.first_tbl) continue;
        const uintptr_t d = s.dict;
        put_back_side(i, "'s first throw table is another object now (its hit data made again)");
        s = Side{};
        clear_release_rows(i);
        s.dict = d;                                   // looked at again from the next frame
    }
}

// =====================================================================================================================
// The Test Room: a Custom Room slot whose battles have the shortened neutral throw (the header; throw_kd_logic.hpp's room_*)
// =====================================================================================================================

struct RoomTypes {
    TD* ccp = nullptr;                      // app.CustomRoomCreateParam (Create Room, and Change Room Settings)
    TD* spin = nullptr;                     // app.UIPartsSpin: a Battle Slot row
    TD* text_list = nullptr;                // app.UIPartsTextList: its values
    TD* ticket = nullptr;                   // app.network.api.HatoClientAPI.Component.PostAuthCustomRoomTicketIn
    TD* rule_req = nullptr;                 // app.network.rpc.CustomRoomSessionRpc.RuleChangeReq
    TD* manager = nullptr;                  // app.CustomRoomManager
    TD* table = nullptr;                    // app.UIPartsCustomRoomSimpleTable (the lobby)
    API::Field* ccp_mode = nullptr;         // CustomRoomCreateParam.<ModeSetting> (its ModeGroup)
    API::Field* cab[kCabinets] = {};        // ModeGroup.<CabinetA..D>
    API::Field* spin_data = nullptr;        // ModeGroup.SpinData: Dictionary<UIPartsSpin, List<UInt32>>
    Method* get_child = nullptr;            // UIPartsSpin.GetChild(Int32)
    Method* get_num = nullptr;              // UIPartsSpin.get_Num / set_Num (optional: the row's own number)
    Method* set_num = nullptr;
    API::Field* texts = nullptr;            // UIPartsTextList._textList, _selectIndex
    API::Field* select = nullptr;
    API::Field* def_mode = nullptr;         // CustomRoomCreateParam.DefaultSetting.ModeSetting
    API::Field* def_cab[kCabinets] = {};    // ModeGroup.DefaultSetting.CabinetA_Index..CabinetD_Index
    int ticket_arg = 2;                     // PostCustomRoomTicket's body in the hook's arguments
    API::Field* tk_join = nullptr;          // the ticket: join_type, setting, other_settings_bit
    int tk_join_size = 0;
    API::Field* tk_setting = nullptr;
    API::Field* tk_bits = nullptr;
    API::Field* tk_rule[3] = {};            // setting.versus_rule, training_rule, extreme_rule
    API::Field* tk_list[3] = {};            // their enable_versus / training / extreme _cabinet_idx
    API::Field* rc_rule = nullptr;          // RuleChangeReq.Rule, .OtherSettingsBit
    API::Field* rc_bits = nullptr;
    API::Field* rc_rules[3] = {};           // Rule.VersusRule, TrainingRule, ExtremeRule
    API::Field* rc_list[3] = {};            // their EnableVersus / Training / Extreme CabinetIdx
    API::Field* m_room = nullptr;           // CustomRoomManager.<RoomInfo>, <MatchEstablishInfo>
    API::Field* m_est = nullptr;
    API::Field* ri_bits = nullptr;          // RoomInfo.OtherSettingsBit
    API::Field* est_type = nullptr;         // CustomRoomCabinetMatchEstablishInfo.CabinetType, .BattleBoothMatchEstablishInfo
    API::Field* est_booth = nullptr;
    API::Field* be_info = nullptr;          // BattleBoothMatchEstablishInfo.BattleBoothInfo
    API::Field* bi_id = nullptr;            // BattleBoothInfo.BoothId
    API::Field* table_mode = nullptr;       // UIPartsCustomRoomSimpleTable.Mode (a via.gui.Text field, no getter); optional: the label
    // the room's own cabinet lists (optional: the kinds a room settings change keeps) and the seat (optional)
    bool training_ok = false;
    API::Field* ri_rule = nullptr;          // RoomInfo.Rule: .VersusRule / .TrainingRule / .ExtremeRule, their cabinet lists
    API::Field* ri_rules[3] = {};
    API::Field* ri_list[3] = {};
    Method* sit[2] = {};                    // CustomRoomManager.GetSitBoothInfo, GetJoinBoothInfo (optional: the booth sat at)
    TD* booth_info = nullptr;               // their CustomRoomBattleBoothInfo: CabinetType, BattleBoothInfo.BoothId
    API::Field* bb_type = nullptr;
    API::Field* bb_info = nullptr;
    API::Field* bb_id = nullptr;
    // View Room Settings (optional: missing, the in-room editor's rows stay the game's and a save keeps the room's marks)
    bool view_ok = false;
    TD* mode_group = nullptr;               // CustomRoomCreateParam+ModeGroup: ChangePattern, SetSingleSetting
    TD* mode_setting = nullptr;             // ModeGroup+DefaultSetting (CabinetA_Index..: def_cab), the setting the rows are set from
    bool mode_setting_vt = false;           // a struct (the hook's argument points at it)
    Method* spin_num = nullptr;             // UIPartsSpin.get_Num (the log only)
    TD* def = nullptr;                      // CustomRoomCreateParam+DefaultSetting (GetCreateSetting's)
    API::Field* ccp_override = nullptr;     // CustomRoomCreateParam.OverrideSetting (optional: a DefaultSetting, the room's own?)
} R;

std::atomic<bool> g_room_ready{false};      // every name found, hooks in, not turned off
std::atomic<unsigned> g_slots{0};           // settings.json "test_room_slots"
std::atomic<bool> g_slots_dirty{false};     // to be written by frame()
std::atomic<uintptr_t> g_ccp{0};            // the last room settings screen seen (checked before use)
std::atomic<uint32_t> g_ccp_seq{0};         // its InitControl / BeforeShowObject calls so far
std::atomic<uint32_t> g_ticket_seq{0};      // g_ccp_seq at the last room ticket (a room created or joined)
std::atomic<unsigned> g_labelled{0};        // the lobby booths whose label was told in the log
std::atomic<uint32_t> g_open_frame{0};      // the frame the room settings screen last opened (BeforeShowObject / InitControl)
std::atomic<uint32_t> g_view_frame{~0u};    // the frame View Room Settings' rows were last set from the room's marks (inside a room)
std::atomic<uint32_t> g_view_fills{0};      // ModeGroup.SetSingleSetting calls seen in a room since that opening (the log)
thread_local int tl_open = 0;               // inside the screen's BeforeShowObject / InitControl (its own build)
std::atomic<uint32_t> g_open_rows{~0u};     // View Room Settings' 4 rows when its opening was over (8 bits each, 0xFF: not read)
std::atomic<uintptr_t> g_open_rows_ccp{0};  // ... on that screen
std::atomic<uintptr_t> g_rows[kCabinets];   // its rows' text lists (the log of who sets them: pre_row)
std::atomic<uint32_t> g_row_logs{0};        // pre_row's lines since that opening
uintptr_t g_est_said = 0;                   // the last MatchEstablishInfo told in the log (game thread)
std::atomic<int> g_live_room_n{0};          // the values of the last live Test Room battle, and its last frame (match_ended)
std::atomic<int> g_live_room_p{0};
std::atomic<int> g_live_room_d{0};
std::atomic<int> g_live_room_r{0};
std::atomic<uint32_t> g_live_room_frame{0};
std::atomic<int> g_live_room_hs{-1};        // its input handshake (handshake.cpp): -1 not decided, 0 nothing applied, 1 applied
std::atomic<int> g_replay_n{0};             // the replay set up: its match's values (0 / 0: not a Test Room match)
std::atomic<int> g_replay_p{0};
std::atomic<int> g_replay_d{0};
std::atomic<int> g_replay_r{0};             // (its Parry Drive Rush Specials: 0 / 1)
std::mutex g_matches_mx;                    // throw_kd_matches.json, as read (g_matches, g_matches_stamp)
std::vector<std::pair<std::string, MatchValues>> g_matches;
uint64_t g_matches_stamp = ~0ull;
const char* kMatches = "reframework/data/SF6_CostumeSlots_data/throw_kd_matches.json";

bool room_on() { return g_room_ready.load(std::memory_order_relaxed) && !g_off.load(std::memory_order_relaxed); }
void room_off(const std::string& why) {
    if (!g_room_ready.exchange(false)) return;
    logf("throw kd: Test Room OFF until the game restarts: %s", why.c_str());
}
std::string slot_letters(unsigned slots) {
    std::string s;
    for (int k = 0; k < kCabinets; ++k)
        if (slots & (1u << k)) {
            if (!s.empty()) s += ", ";
            s += static_cast<char>('A' + k);
        }
    return s.empty() ? std::string("none") : s;
}
bool is_a(Obj* o, TD* td) {
    TD* t = alive(o) ? o->get_type_definition() : nullptr;
    return t && td && (t == td || t->is_derived_from(td));
}

// A field by its name or its property's backing field; nullptr (and `why`) when missing or of another type (`type`: a full name,
// "int": any integer, nullptr: any)
API::Field* rfld(TD* td, const char* name, std::string& why, const char* type = nullptr) {
    API::Field* f = td ? field_of(td, name) : nullptr;
    if (!f && td) f = field_of(td, (std::string("<") + name + ">k__BackingField").c_str());
    if (!f) {
        if (why.empty()) why = td_name(td) + "." + name + " missing";
        return nullptr;
    }
    if (type) {
        const bool fits = std::strcmp(type, "int") == 0 ? int_size(f->get_type()) != 0 : td_name(f->get_type()) == type;
        if (!fits) {
            if (why.empty()) why = td_name(td) + "." + name + " is a " + td_name(f->get_type()) + ", not a " + type;
            return nullptr;
        }
    }
    return f;
}
TD* ftype(API::Field* f) { return f ? f->get_type() : nullptr; }

bool room_types(std::string& why) {
    auto* tdb = api().tdb();
    R.ccp = tdb->find_type("app.CustomRoomCreateParam");
    R.spin = tdb->find_type("app.UIPartsSpin");
    R.text_list = tdb->find_type("app.UIPartsTextList");
    R.ticket = tdb->find_type("app.network.api.HatoClientAPI.Component.PostAuthCustomRoomTicketIn");
    R.rule_req = tdb->find_type("app.network.rpc.CustomRoomSessionRpc.RuleChangeReq");
    R.manager = tdb->find_type("app.CustomRoomManager");
    R.table = tdb->find_type("app.UIPartsCustomRoomSimpleTable");
    if (!R.ccp || !R.spin || !R.text_list || !R.ticket || !R.rule_req || !R.manager || !R.table) {
        why = strf("a type is missing (CustomRoomCreateParam %d, UIPartsSpin %d, UIPartsTextList %d, PostAuthCustomRoomTicketIn %d, "
                   "RuleChangeReq %d, CustomRoomManager %d, UIPartsCustomRoomSimpleTable %d)", R.ccp != nullptr, R.spin != nullptr,
                   R.text_list != nullptr, R.ticket != nullptr, R.rule_req != nullptr, R.manager != nullptr, R.table != nullptr);
        return false;
    }
    static const char* const kCab[kCabinets] = { "CabinetA", "CabinetB", "CabinetC", "CabinetD" };
    static const char* const kCabIndex[kCabinets] = { "CabinetA_Index", "CabinetB_Index", "CabinetC_Index", "CabinetD_Index" };
    // the screen
    R.ccp_mode = rfld(R.ccp, "ModeSetting", why);
    TD* mode_group = ftype(R.ccp_mode);
    for (int k = 0; k < kCabinets; ++k) R.cab[k] = rfld(mode_group, kCab[k], why);
    R.spin_data = rfld(mode_group, "SpinData", why);
    R.get_child = method_of(R.spin, "GetChild", 1);
    R.get_num = method_of(R.spin, "get_Num", 0);
    R.set_num = method_of(R.spin, "set_Num", 1);
    R.texts = rfld(R.text_list, "_textList", why);
    R.select = rfld(R.text_list, "_selectIndex", why, "System.Int32");
    if (!R.get_child && why.empty()) why = "UIPartsSpin.GetChild missing";
    // the saved setting
    Method* gcs = method_of(R.ccp, "GetCreateSetting", 1);
    TD* def = nullptr;
    if (gcs) {
        const auto ps = gcs->get_params();
        if (ps.size() == 1) def = reinterpret_cast<TD*>(ps[0].t);
    }
    if (!def && why.empty()) why = "CustomRoomCreateParam.GetCreateSetting(DefaultSetting) missing";
    R.def_mode = rfld(def, "ModeSetting", why);
    for (int k = 0; k < kCabinets; ++k) R.def_cab[k] = rfld(ftype(R.def_mode), kCabIndex[k], why, "System.Int32");
    if (why.empty()) {   // View Room Settings: the ModeGroup's own fill of its rows (optional: told, the rest stays on)
        std::string vw;
        auto param0 = [](Method* m) -> TD* {
            if (!m) return nullptr;
            const auto ps = m->get_params();
            return ps.empty() ? nullptr : reinterpret_cast<TD*>(ps[0].t);
        };
        Method* single = method_of(mode_group, "SetSingleSetting", 1);
        Method* pattern = method_of(mode_group, "ChangePattern", 0);
        R.mode_group = mode_group;
        R.mode_setting = ftype(R.def_mode);
        R.mode_setting_vt = R.mode_setting && R.mode_setting->is_valuetype();
        R.spin_num = R.get_num;
        if (!single || !pattern)
            vw = strf("a method is missing (ModeGroup.SetSingleSetting %d, ChangePattern %d)", single != nullptr, pattern != nullptr);
        else if (param0(single) != R.mode_setting)
            vw = "ModeGroup.SetSingleSetting does not take " + td_name(R.mode_setting);
        else if (R.mode_setting_vt && R.mode_setting->get_valuetype_size() <= 8)
            vw = strf("%s is a struct of %u bytes (passed by value: not read)", td_name(R.mode_setting).c_str(), R.mode_setting->get_valuetype_size());
        R.view_ok = vw.empty();
        if (!R.view_ok) logf("throw kd: Test Room: View Room Settings left as the game shows it (%s): a save there keeps the room's marks", vw.c_str());
        R.def = def;
        std::string ow;                              // OverrideSetting: optional (missing: only SetSingleSetting's setting is shown as the room's)
        R.ccp_override = rfld(R.ccp, "OverrideSetting", ow);
        if (R.ccp_override && R.ccp_override->get_type() != def) R.ccp_override = nullptr;
    }
    // the ticket
    R.tk_join = rfld(R.ticket, "join_type", why, "int");
    R.tk_join_size = R.tk_join ? int_size(R.tk_join->get_type()) : 0;
    R.tk_setting = rfld(R.ticket, "setting", why);
    R.tk_bits = rfld(R.ticket, "other_settings_bit", why, "System.UInt32");
    static const char* const kTkRule[3] = { "versus_rule", "training_rule", "extreme_rule" };
    static const char* const kTkList[3] = { "enable_versus_cabinet_idx", "enable_training_cabinet_idx", "enable_extreme_cabinet_idx" };
    for (int i = 0; i < 3; ++i) {
        R.tk_rule[i] = rfld(ftype(R.tk_setting), kTkRule[i], why);
        R.tk_list[i] = rfld(ftype(R.tk_rule[i]), kTkList[i], why);
    }
    // the in-room change
    R.rc_rule = rfld(R.rule_req, "Rule", why);
    R.rc_bits = rfld(R.rule_req, "OtherSettingsBit", why, "System.UInt32");
    static const char* const kRcRule[3] = { "VersusRule", "TrainingRule", "ExtremeRule" };
    static const char* const kRcList[3] = { "EnableVersusCabinetIdx", "EnableTrainingCabinetIdx", "EnableExtremeCabinetIdx" };
    for (int i = 0; i < 3; ++i) {
        R.rc_rules[i] = rfld(ftype(R.rc_rule), kRcRule[i], why);
        R.rc_list[i] = rfld(ftype(R.rc_rules[i]), kRcList[i], why);
    }
    // the room and its battles
    R.m_room = rfld(R.manager, "RoomInfo", why);
    R.m_est = rfld(R.manager, "MatchEstablishInfo", why);
    R.ri_bits = rfld(ftype(R.m_room), "OtherSettingsBit", why, "System.UInt32");
    R.est_type = rfld(ftype(R.m_est), "CabinetType", why, "System.UInt16");
    R.est_booth = rfld(ftype(R.m_est), "BattleBoothMatchEstablishInfo", why);
    R.be_info = rfld(ftype(R.est_booth), "BattleBoothInfo", why);
    R.bi_id = rfld(ftype(R.be_info), "BoothId", why, "System.UInt32");
    {   // the lobby label only: a missing field turns the label off, never the Test Room
        std::string label_why;
        R.table_mode = rfld(R.table, "Mode", label_why, "via.gui.Text");
        if (!R.table_mode) logf("throw kd: Test Room: no lobby label (%s)", label_why.c_str());
    }
    {   // the Training Test Room's battle side and the kinds kept at a room settings change: the room's own lists
        std::string tr_why;
        R.ri_rule = rfld(ftype(R.m_room), "Rule", tr_why);
        for (int i = 0; i < 3; ++i) {
            R.ri_rules[i] = rfld(ftype(R.ri_rule), kRcRule[i], tr_why);
            R.ri_list[i] = rfld(ftype(R.ri_rules[i]), kRcList[i], tr_why);
        }
        R.training_ok = tr_why.empty();
        if (!R.training_ok)
            logf("throw kd: Test Room: the room's own cabinet lists are not read (%s): a room settings change keeps a marked slot found "
                 "in either list", tr_why.c_str());
        // the booth the player sits at (optional: else any marked training cabinet of the room)
        std::string sit_why;
        R.sit[0] = method_of(R.manager, "GetSitBoothInfo", 0);
        R.sit[1] = method_of(R.manager, "GetJoinBoothInfo", 0);
        Method* any = R.sit[0] ? R.sit[0] : R.sit[1];
        R.booth_info = any ? any->get_return_type() : nullptr;
        R.bb_type = rfld(R.booth_info, "CabinetType", sit_why, "System.UInt16");
        R.bb_info = rfld(R.booth_info, "BattleBoothInfo", sit_why);
        R.bb_id = rfld(ftype(R.bb_info), "BoothId", sit_why, "System.UInt32");
        if (!any || !sit_why.empty()) {
            R.sit[0] = R.sit[1] = nullptr;
            logf("throw kd: Test Room: the cabinet sat at is not read (%s): in a room's training area, any marked cabinet of the room counts",
                 any ? sit_why.c_str() : "no GetSitBoothInfo / GetJoinBoothInfo");
        }
    }
    return why.empty();
}

// ---- small reads and writes (nothing here throws inside the game) ----
template <class V> bool read_at(const Ref& r, API::Field* f, V& out) {
    void* p = r.p && f ? f->get_data_raw(r.p, r.vt) : nullptr;
    if (!p) return false;
    std::memcpy(&out, p, sizeof out);
    return true;
}
Obj* room_manager() { return api().get_managed_singleton("app.CustomRoomManager"); }
// The current room's other settings bits; false when there is no room
bool room_bits(uint32_t& out) {
    Obj* m = room_manager();
    return is_a(m, R.manager) && read_at(sub(ref_of(m), R.m_room), R.ri_bits, out);
}

// A List of integers (List<Int32>, List<UInt32>, List<Byte>): its methods and element size, once per list type
struct IntList { Method* count = nullptr; Method* item = nullptr; Method* add = nullptr; Method* clear = nullptr; int size = 0; };
const IntList* int_list(Obj* l) {
    static std::map<TD*, IntList> cache;
    if (!alive(l)) return nullptr;
    TD* td = l->get_type_definition();
    auto it = cache.find(td);
    if (it == cache.end()) {
        IntList m;
        m.count = method_of(td, "get_Count", 0);
        m.item = method_of(td, "get_Item", 1);
        m.add = method_of(td, "Add", 1);
        m.clear = method_of(td, "Clear", 0);
        m.size = m.item ? int_size(m.item->get_return_type()) : 0;
        it = cache.emplace(td, m).first;
    }
    const IntList& m = it->second;
    return m.count && m.item && m.add && m.clear && m.size ? &m : nullptr;
}
bool list_ints(Obj* l, std::vector<int>& out) {
    const IntList* m = int_list(l);
    if (!m) return false;
    const Ret rc = call(m->count, l);
    if (rc.exception_thrown) return false;
    out.clear();
    for (int32_t i = 0; i < static_cast<int32_t>(rc.dword) && i < 64; ++i) {
        const Ret r = call(m->item, l, { arg_i32(i) });
        if (r.exception_thrown) return false;
        out.push_back(m->size == 1 ? r.byte : m->size == 2 ? static_cast<int16_t>(r.word) : static_cast<int32_t>(r.dword));
    }
    return true;
}
bool list_set_ints(Obj* l, const std::vector<int>& v) {
    const IntList* m = int_list(l);
    if (!m || call(m->clear, l).exception_thrown) return false;
    for (int x : v)
        if (call(m->add, l, { arg_i32(x) }).exception_thrown) return false;
    return true;
}
std::string ints_text(const std::vector<int>& v) {
    std::string s;
    for (int x : v) s += strf("%s%d", s.empty() ? "" : ",", x);
    return "[" + s + "]";
}
// A List of objects: Add (once per list type)
bool list_add_obj(Obj* l, Obj* item) {
    static std::map<TD*, Method*> cache;
    if (!alive(l)) return false;
    TD* td = l->get_type_definition();
    auto it = cache.find(td);
    if (it == cache.end()) it = cache.emplace(td, method_of(td, "Add", 1)).first;
    return it->second && !call(it->second, l, { arg_obj(item) }).exception_thrown;
}
// A Dictionary's value for an object key (ContainsKey first: never a throw in the game)
Obj* dict_get_obj(Obj* d, Obj* key) {
    if (!alive(d) || !key) return nullptr;
    TD* td = d->get_type_definition();
    Method* has = method_of(td, "ContainsKey", 1);
    Method* get = method_of(td, "get_Item", 1);
    if (!has || !get) return nullptr;
    const Ret r = call(has, d, { arg_obj(key) });
    if (r.exception_thrown || !r.byte) return nullptr;
    Obj* v = call_obj(get, d, { arg_obj(key) });
    return alive(v) ? v : nullptr;
}

// ---- the room settings screen ----
Obj* text_list_of(Obj* spin) {
    if (!is_a(spin, R.spin)) return nullptr;
    Obj* c = call_obj(R.get_child, spin, { arg_i32(0) });
    return is_a(c, R.text_list) ? c : nullptr;
}
Obj* slot_spin(Obj* ccp, int k) { return obj_at(obj_at(ccp, R.ccp_mode), R.cab[k]); }
int32_t text_index(Obj* tl) {
    int32_t v = -1;
    return read_at(ref_of(tl), R.select, v) ? v : -1;
}
Obj* live_ccp() {
    Obj* p = reinterpret_cast<Obj*>(g_ccp.load());
    return is_a(p, R.ccp) ? p : nullptr;
}
// The slots whose row shows one of our values now: Test Room (versus) or Training Test Room (training)
void live_slots(Obj* ccp, unsigned& versus, unsigned& training) {
    versus = training = 0;
    for (int k = 0; k < kCabinets; ++k) {
        Obj* tl = text_list_of(slot_spin(ccp, k));
        if (!tl || list_count(obj_at(tl, R.texts)) != kGameSlotValues + kOurSlotValues) continue;
        const int32_t i = text_index(tl);
        if (i == kTestRoomIndex) versus |= 1u << k;
        else if (i == kTrainingTestIndex) training |= 1u << k;
    }
}

// The screen's 4 rows, each holding our values: the slots on Test Room / Training Test Room; false when a row is not ours (the
// game's 3 values only) or not read
bool live_rows(Obj* ccp, unsigned& versus, unsigned& training, uint32_t& rows) {
    versus = training = 0;
    rows = ~0u;
    for (int k = 0; k < kCabinets; ++k) {
        Obj* tl = text_list_of(slot_spin(ccp, k));
        if (!tl || list_count(obj_at(tl, R.texts)) != kGameSlotValues + kOurSlotValues) return false;
        const int32_t i = text_index(tl);
        rows = (rows & ~(0xFFu << (8 * k))) | (static_cast<uint32_t>(i >= 0 && i < 0xFF ? i : 0xFF) << (8 * k));
        if (i == kTestRoomIndex) versus |= 1u << k;
        else if (i == kTrainingTestIndex) training |= 1u << k;
    }
    return true;
}
// The 4 rows' indexes, whatever their lists hold (8 bits each, 0xFF: not read)
uint32_t rows_now(Obj* ccp) {
    uint32_t rows = ~0u;
    for (int k = 0; k < kCabinets; ++k) {
        Obj* tl = text_list_of(slot_spin(ccp, k));
        const int32_t i = tl ? text_index(tl) : -1;
        rows = (rows & ~(0xFFu << (8 * k))) | (static_cast<uint32_t>(i >= 0 && i < 0xFF ? i : 0xFF) << (8 * k));
    }
    return rows;
}
std::string rows_text(uint32_t rows) {
    std::string s;
    for (int k = 0; k < kCabinets; ++k) {
        const uint32_t v = (rows >> (8 * k)) & 0xFFu;
        s += strf("%s%c %s", s.empty() ? "" : ", ", 'A' + k, v == 0xFFu ? "?" : std::to_string(v).c_str());
    }
    return s;
}
// The screen's rows (inside a room): their text lists, for pre_row's log
void note_rows(Obj* mg) {
    for (int k = 0; k < kCabinets; ++k) g_rows[k].store(reinterpret_cast<uintptr_t>(text_list_of(obj_at(mg, R.cab[k]))));
}
// View Room Settings' rows set from the room's marks at the last opening of the screen (both within a frame of each other)
bool view_filled() {
    const uint32_t v = g_view_frame.load(), o = g_open_frame.load();
    return v != ~0u && (v - o <= 1 || o - v <= 1);
}

// Each slot row holding exactly the game's 3 values gets "Test Room" (worth One on One: its SpinData list gets 1) and "Training
// Test Room" (worth Training: 3)
void add_values_mg(Obj* mg) {
    Obj* sd = obj_at(mg, R.spin_data);
    int texts = 0, values = 0;
    for (int k = 0; k < kCabinets; ++k) {
        Obj* spin = obj_at(mg, R.cab[k]);
        Obj* lst = obj_at(text_list_of(spin), R.texts);
        if (lst && list_count(lst) == kGameSlotValues) {
            int added = 0;
            for (words::W w : { words::W::RoomTest, words::W::RoomTrainingTest }) {
                Obj* s = new_string(words::tr(w));
                if (!s) break;
                s->add_ref();
                const bool ok = list_add_obj(lst, s);
                s->release();
                if (!ok) break;
                ++added;
            }
            if (added == kOurSlotValues) ++texts;
        }
        Obj* vals = dict_get_obj(sd, spin);
        std::vector<int> v;
        if (vals && list_count(vals) == kGameSlotValues && list_ints(vals, v)) {
            v.push_back(static_cast<int>(kSlotModeVersus));
            v.push_back(static_cast<int>(kSlotModeTraining));
            if (list_set_ints(vals, v)) ++values;
        }
    }
    if (texts || values)
        logf("throw kd: Test Room: %d slot row(s) given the values \"Test Room\" and \"Training Test Room\", %d value list(s) given One on One "
             "(1) and Training (3)", texts, values);
}
void add_values(Obj* ccp) { add_values_mg(obj_at(ccp, R.ccp_mode)); }

// GetCreateSetting's setting (what the game saves): our index 3 saved as One on One (0), 4 as Training (2); the slots kept in
// settings.json (bits 0..3 Test Room, 4..7 Training Test Room)
void keep_slots(Obj* setting) {
    const Ref ms = sub(ref_of(setting), R.def_mode);
    if (!ms.p) return;
    unsigned versus = 0, training = 0;
    for (int k = 0; k < kCabinets; ++k) {
        int32_t* idx = static_cast<int32_t*>(R.def_cab[k]->get_data_raw(ms.p, ms.vt));
        if (!idx) continue;
        if (*idx == kTestRoomIndex) { *idx = kGameIndexVersus; versus |= 1u << k; }
        else if (*idx == kTrainingTestIndex) { *idx = kGameIndexTraining; training |= 1u << k; }
    }
    const unsigned slots = versus | (training << 4);
    if (g_slots.exchange(slots) != slots) {
        g_slots_dirty.store(true);
        logf("throw kd: Test Room slot(s) saved: Test Room %s, Training Test Room %s (the game's save holds One on One / Training there, "
             "settings.json keeps them)", slot_letters(versus).c_str(), slot_letters(training).c_str());
    }
}

// A ticket's setting: its cabinet lists with the Test Room slots made One on One, the Training Test Room slots Training; false
// (`text`: why) when not
bool fix_lists(const Ref& setting, API::Field* const rule_f[3], API::Field* const list_f[3], unsigned versus, unsigned training,
               std::string& text) {
    Obj* l[3] = {};
    std::vector<int> v[3];
    for (int i = 0; i < 3; ++i) {
        l[i] = sub(sub(setting, rule_f[i]), list_f[i]).obj();
        if (l[i] && !list_ints(l[i], v[i])) { text = strf("cabinet list %d not read", i); return false; }
    }
    if ((versus && !l[0]) || (training && !l[1])) { text = "no versus / training cabinet list"; return false; }
    const std::string before = "versus " + ints_text(v[0]) + " training " + ints_text(v[1]) + " extreme " + ints_text(v[2]);
    mark_lists(v[0], v[1], v[2], versus, training);
    for (int i = 0; i < 3; ++i)
        if (l[i] && !list_set_ints(l[i], v[i])) { text = strf("cabinet list %d not written", i); return false; }
    text = before + " -> versus " + ints_text(v[0]) + " training " + ints_text(v[1]) + " extreme " + ints_text(v[2]);
    return true;
}
// The marker's N: the room master's own "Throw Knockdown Online" row (Wael 15/12; Off: 0)
int creator_frames() {
    int n = g_frames_online.load(std::memory_order_relaxed);
    if (n < 0) {                                     // (read at install_hooks; this only if a hook came first)
        n = sanitize(costumes::throw_kd_online());
        g_frames_online.store(n);
    }
    return n;
}

// The marker's P: the room master's own "Throw Protection Online" row (0: the game's own)
int creator_prot() {
    int p = g_prot_online.load(std::memory_order_relaxed);
    if (p < 0) {
        p = sanitize_prot(costumes::throw_prot_online());
        g_prot_online.store(p);
    }
    return p;
}
std::string prot_text(int p) { return p > 0 ? strf("protection %d F", p) : std::string("the game's protection"); }
// The marker's distance: the room master's own "Throw Distance Online" row (0: the game's own)
int creator_dist() {
    int d = g_dist_online.load(std::memory_order_relaxed);
    if (d < 0) {
        d = sanitize_dist(costumes::throw_dist_online());
        g_dist_online.store(d);
    }
    return d;
}
std::string dist_text(int d) { return d > 0 ? strf("+%d cm", d) : std::string("the game's distance"); }
// The marker's raw Drive Rush bit: the room master's own "Parry Drive Rush Specials Online" row (0: the game's own)
int creator_rdr() {
    int r = g_rdr_online.load(std::memory_order_relaxed);
    if (r < 0) {
        r = rawdr::sanitize(costumes::raw_dr_online());
        g_rdr_online.store(r);
    }
    return r;
}
std::string rdr_text(int r) { return r > 0 ? std::string("specials blocked in a raw Drive Rush") : std::string("the game's raw Drive Rush"); }

// PostCustomRoomTicket's body: a room created (join_type 1) with Test Room slots
void on_ticket(Obj* req) {
    g_ticket_seq.store(g_ccp_seq.load());
    if (!is_a(req, R.ticket) || read_int(req, R.tk_join, R.tk_join_size) != 1) return;
    Obj* ccp = live_ccp();
    unsigned versus = 0, training = 0;
    if (ccp) live_slots(ccp, versus, training);
    const unsigned slots = versus | training;
    uint32_t* bits = static_cast<uint32_t*>(R.tk_bits->get_data_raw(req, false));
    if (!bits) return;
    const uint32_t before = *bits;
    if (!slots && !(before & kOursMask)) return;     // nothing of ours
    std::string text = "no Test Room slot";
    if (slots && !fix_lists(sub(ref_of(req), R.tk_setting), R.tk_rule, R.tk_list, versus, training, text)) {
        room_off("the room's ticket: " + text);
        return;
    }
    *bits = with_marker(before, room_marker(slots, creator_frames(), creator_prot(), creator_dist(), creator_rdr()));
    const int n = creator_frames();
    logf("throw kd: Test Room: room created with Test Room slot(s) %s, Training Test Room slot(s) %s, %s, %s, %s, %s: %s; other_settings_bit "
         "0x%08X -> 0x%08X", slot_letters(versus).c_str(), slot_letters(training).c_str(),
         n ? strf("-%d F", n).c_str() : "0 F (Throw Knockdown Online Off)", prot_text(creator_prot()).c_str(), dist_text(creator_dist()).c_str(),
         rdr_text(creator_rdr()).c_str(), text.c_str(), before, *bits);
}

// Room.RuleChangeReq's request: the room master saved Change Room Settings
void on_rule_change(Obj* req) {
    if (!is_a(req, R.rule_req)) return;
    uint32_t* bits = static_cast<uint32_t*>(R.rc_bits->get_data_raw(req, false));
    if (!bits) return;
    const uint32_t before = *bits;
    uint32_t rb = 0;
    if (!room_bits(rb)) return;
    // Without View Room Settings' rows (below): the room's marked slots are kept, except a slot the master turned into another
    // kind: a Test Room stays one while it is in the request's One on One list, a Training Test Room while it is in its Training
    // list (throw_kd_logic.hpp's keep_marked; the kinds before: the room's own lists)
    const unsigned marked = marked_slots(rb);
    unsigned slots = marked;
    std::vector<int> av, at, bv, bt;
    const Ref ar = sub(ref_of(req), R.rc_rule);
    bool after_ok = list_ints(sub(sub(ar, R.rc_rules[0]), R.rc_list[0]).obj(), av) && list_ints(sub(sub(ar, R.rc_rules[1]), R.rc_list[1]).obj(), at);
    bool before_ok = false;
    if (R.training_ok) {
        Obj* m = room_manager();
        const Ref br = sub(sub(ref_of(m), R.m_room), R.ri_rule);
        before_ok = list_ints(sub(sub(br, R.ri_rules[0]), R.ri_list[0]).obj(), bv) && list_ints(sub(sub(br, R.ri_rules[1]), R.ri_list[1]).obj(), bt);
    }
    if (marked && after_ok)
        slots = keep_marked(marked, cabinet_mask(bv), cabinet_mask(bt), cabinet_mask(av), cabinet_mask(at), before_ok);
    // View Room Settings (Wael 15/12): its rows (each holding our values) read now: a row on Test Room is saved One on One and
    // marked, on Training Test Room Training and marked (the request's lists made to agree: fix_lists, then read again); a row the
    // player moved elsewhere since the screen's opening was over: unmarked; a row as the opening left it: the room's mark kept
    // (saved_marks; 15/12 20:57: the opening left the marked slots on the game's One on One / Training). Not read: marks kept.
    unsigned sv = 0, st = 0;
    uint32_t rows = ~0u;
    Obj* ccp = R.view_ok && g_ccp_seq.load() > g_ticket_seq.load() ? live_ccp() : nullptr;
    const bool shown = ccp && live_rows(ccp, sv, st, rows);
    std::string from = "kept from the room's marks (View Room Settings' rows not read)";
    if (shown) {
        const bool snap = g_open_rows_ccp.load() == reinterpret_cast<uintptr_t>(ccp);
        const uint32_t opened = snap ? g_open_rows.load() : rows;   // (not read at the opening: every row as it is, untouched)
        const unsigned changed = rows_changed(opened, rows);
        from = strf("from View Room Settings' rows: now %s, when its opening was over %s, moved since %s; on Test Room %s, Training Test Room %s",
                    rows_text(rows).c_str(), snap ? rows_text(opened).c_str() : "not read", slot_letters(changed).c_str(), slot_letters(sv).c_str(),
                    slot_letters(st).c_str());
        if (sv | st) {
            std::string text;
            const bool fixed = fix_lists(ar, R.rc_rules, R.rc_list, sv, st, text);
            from += fixed ? "; the request's lists " + text : "; the request's lists NOT fixed: " + text;
            after_ok = list_ints(sub(sub(ar, R.rc_rules[0]), R.rc_list[0]).obj(), av) && list_ints(sub(sub(ar, R.rc_rules[1]), R.rc_list[1]).obj(), at);
        }
        slots = saved_marks(true, changed, sv, st, after_ok ? cabinet_mask(av) : 0u, after_ok ? cabinet_mask(at) : 0u, slots);
    }
    // N: the master's own Throw Knockdown Online row now (Wael 15/12: the room's value is set when the room is created and when
    // its master saves Change Room Settings)
    const uint32_t marker = room_marker(slots, creator_frames(), creator_prot(), creator_dist(), creator_rdr());
    const uint32_t after = with_marker(before, marker);
    if (after == before && !marker) return;          // nothing of ours, before or after
    *bits = after;
    logf("throw kd: Test Room: room settings changed: slot(s) %s marked (%s; the room's were %s), N %d F, P %d, X %d cm, raw DR %s (room 0x%08X; "
         "before versus %s training %s, after versus %s training %s); OtherSettingsBit 0x%08X -> 0x%08X", slot_letters(slots).c_str(), from.c_str(),
         slot_letters(marked).c_str(),
         slots ? creator_frames() : 0, slots ? creator_prot() : 0, slots ? creator_dist() : 0, slots && creator_rdr() ? "specials blocked" : "the game's", rb,
         before_ok ? ints_text(bv).c_str() : "not read", before_ok ? ints_text(bt).c_str() : "not read",
         after_ok ? ints_text(av).c_str() : "not read", after_ok ? ints_text(at).c_str() : "not read", before, after);
}

// The lobby's table of a booth the room marks: "Test Room" on a One on One, "Training Test Room" on a Training
void on_table(Obj* table, int64_t cabinet_type, uint32_t booth) {
    if ((cabinet_type != kCabinetVersus && cabinet_type != kCabinetTraining) || !is_a(table, R.table)) return;
    uint32_t rb = 0;
    if (!room_bits(rb) || !room_marked(rb, booth)) return;
    Obj* text = nullptr;
    if (!R.table_mode || !read_at(ref_of(table), R.table_mode, text) || !alive(text)) return;
    const bool training = cabinet_type == kCabinetTraining;
    ui::set_text(text, words::tr(training ? words::W::RoomTrainingTest : words::W::RoomTest));
    const unsigned bit = booth < 16 ? 1u << (booth + (training ? 16 : 0)) : 0u;
    if (bit && !(g_labelled.fetch_or(bit) & bit))
        logf("throw kd: Test Room: lobby table of booth %u labelled %s (room bits 0x%08X)", booth, training ? "Training Test Room" : "Test Room", rb);
}

// ---- View Room Settings (the room settings editor inside a room, Wael 15/12) ----
// Measured 15/12: opening the screen, the game builds each Battle Slot row (UIPartsTextList.SetMessageList with its 3 values, then
// SetFocusIndex / SetRangeToSpinparts) and sets its index from a setting, inside the screen's own BeforeShowObject / InitControl;
// our values added after those calls came too late: a slot whose setting said 3 stayed on One on One with its number 3. So, from
// the part's own methods while it builds (never a UIFlow state's update, nothing set on a row by us):
//   - CustomRoomCreateParam+ModeGroup.ChangePattern (post: the rows rebuilt) and SetSingleSetting (pre: about to set the rows'
//     indexes): each row holding the game's 3 values gets our two (add_values_mg), so the indexes 3 / 4 are valid;
//   - SetSingleSetting (pre), during the screen's opening only: the setting's indexes as view_index says (a slot the room marks
//     shows Test Room / Training Test Room; one of ours on an unmarked slot goes back to the game's), so the game itself sets the
//     row, its number and its text together; given back after the call (post): the setting the game keeps is left as it was.
// Later fills (a tab, Restore Default Settings) are the player's own: untouched. A save then reads the rows (on_rule_change).
// Also, at the opening only, the screen's OverrideSetting (a DefaultSetting: the room's own, as the 15/12 20:57 log suggests: the
// rows ended on the game's One on One / Training after SetSingleSetting set them from the creator's saved Test Room slots) shows
// the room's marks the same way, given back when the build is over (override_set / override_back).
// Create Room (no room: CustomRoomManager.RoomInfo, set by the game while the player is in a room) is never touched here: its own
// path (on_screen) stays exactly as it was before View Room Settings (15/12 20:57: this part also ran there; no more).
struct FillCall { std::vector<std::pair<int32_t*, int32_t>> back; };
thread_local std::vector<FillCall> tl_fill;
thread_local std::vector<uintptr_t> tl_pattern;
bool opening() { return tl_open > 0 && g_frame - g_open_frame.load(std::memory_order_relaxed) <= 1; }
// SetSingleSetting's setting: a class (the argument is the object) or a struct (the argument points at it)
Ref mode_setting_ref(void* arg) {
    if (!arg) return {};
    if (R.mode_setting_vt) return Ref{ arg, R.mode_setting, true };
    Obj* o = reinterpret_cast<Obj*>(arg);
    return is_a(o, R.mode_setting) ? ref_of(o) : Ref{};
}
void view_fill(Obj* mg, void* arg, FillCall& c) {
    if (!is_a(mg, R.mode_group)) return;
    uint32_t rb = 0;
    if (!room_bits(rb)) return;                       // Create Room (no room yet): its own path only (on_screen), as before
    add_values_mg(mg);                                // the rows built: our values before the game sets their indexes
    note_rows(mg);
    const uint32_t n = g_view_fills.fetch_add(1) + 1;
    if (!opening()) {                                 // a later fill: the player's choices
        if (n <= 2)
            logf("throw kd: Test Room: View Room Settings: ModeGroup.SetSingleSetting after the screen's opening (frame +%u): the rows left as "
                 "the player has them", g_frame - g_open_frame.load());
        return;
    }
    const Ref st = mode_setting_ref(arg);
    if (!st.p) return;
    const unsigned marked = marked_slots(rb);
    int32_t* at[kCabinets] = {};
    std::string text;
    for (int k = 0; k < kCabinets; ++k) {             // read first: every index a slot row's (0..4), else not the setting as read
        at[k] = static_cast<int32_t*>(R.def_cab[k]->get_data_raw(st.p, st.vt));
        if (!at[k] || *at[k] < 0 || *at[k] > kTrainingTestIndex) {
            logf("throw kd: Test Room: View Room Settings: the setting's slot %c index %d is not a slot row's: the rows left as the game sets "
                 "them", 'A' + k, at[k] ? *at[k] : -1);
            return;
        }
    }
    for (int k = 0; k < kCabinets; ++k) {
        int32_t* idx = at[k];
        const int v = view_index(*idx, ((marked >> k) & 1u) != 0, true);
        text += strf("%s%c %d", text.empty() ? "" : ", ", 'A' + k, *idx);
        if (v == *idx) continue;
        text += strf(" -> %d", v);
        c.back.emplace_back(idx, *idx);
        *idx = v;
    }
    g_view_frame.store(g_frame);
    if (n <= 4)
        logf("throw kd: Test Room: View Room Settings: fill %u, the rows set from the room's setting (%s; 3 Test Room, 4 Training Test Room; "
             "the room marks %s, room 0x%08X; the setting given back after)", n, text.c_str(), slot_letters(marked).c_str(), rb);
}
// The screen's build is over (inside a room): its rows as they are now, for the log
void view_told(Obj* ccp) {
    uint32_t rb = 0;
    if (!R.view_ok || !room_bits(rb)) return;
    note_rows(obj_at(ccp, R.ccp_mode));
    g_open_rows.store(rows_now(ccp));                 // what a save compares with (the rows the player has not moved: on_rule_change)
    g_open_rows_ccp.store(reinterpret_cast<uintptr_t>(ccp));
    std::string rows;
    for (int k = 0; k < kCabinets; ++k) {
        Obj* spin = slot_spin(ccp, k);
        Obj* tl = text_list_of(spin);
        int num = -1;
        if (spin && R.spin_num) {
            const Ret r = call(R.spin_num, spin);
            if (!r.exception_thrown) num = static_cast<int32_t>(r.dword);
        }
        rows += strf("%s%c %d of %d (number %d)", rows.empty() ? "" : ", ", 'A' + k, tl ? text_index(tl) : -1,
                     tl ? list_count(obj_at(tl, R.texts)) : -1, num);
    }
    logf("throw kd: Test Room: View Room Settings opened: rows %s; %s", rows.c_str(),
         view_filled() ? "set from the room's marks (3 Test Room, 4 Training Test Room)"
                       : "NOT set through ModeGroup.SetSingleSetting during its opening: as the game shows them; a save keeps the room's marks");
}
// The screen's OverrideSetting at its opening (inside a room): the room's marked slots shown as ours, the same rule as view_fill;
// given back when the build is over (only into the same setting object of the same screen)
struct OverrideBack { uintptr_t ccp; uintptr_t ov; int k; int32_t v; };
thread_local std::vector<OverrideBack> tl_override;
std::atomic<uint32_t> g_override_logs{0};
int32_t* override_index(Obj* ccp, Obj* ov, int k) {
    if (!is_a(ccp, R.ccp) || !R.ccp_override || obj_at(ccp, R.ccp_override) != ov || !is_a(ov, R.def)) return nullptr;
    const Ref ms = sub(ref_of(ov), R.def_mode);
    return ms.p ? static_cast<int32_t*>(R.def_cab[k]->get_data_raw(ms.p, ms.vt)) : nullptr;
}
void override_back() {
    for (auto it = tl_override.rbegin(); it != tl_override.rend(); ++it)
        if (int32_t* p = override_index(reinterpret_cast<Obj*>(it->ccp), reinterpret_cast<Obj*>(it->ov), it->k)) *p = it->v;
    tl_override.clear();
}
void override_set(Obj* ccp) {
    uint32_t rb = 0;
    if (!R.ccp_override || !is_a(ccp, R.ccp) || !room_bits(rb)) return;
    g_row_logs.store(0);
    const bool tell = g_override_logs.fetch_add(1) < 6;
    Obj* ov = obj_at(ccp, R.ccp_override);
    if (!is_a(ov, R.def)) {
        if (tell) logf("throw kd: Test Room: View Room Settings: its OverrideSetting is %s at the opening", ov ? "not a DefaultSetting" : "null");
        return;
    }
    int32_t* at[kCabinets] = {};
    for (int k = 0; k < kCabinets; ++k) {
        at[k] = override_index(ccp, ov, k);
        if (!at[k] || *at[k] < 0 || *at[k] > kTrainingTestIndex) {
            if (tell) logf("throw kd: Test Room: View Room Settings: its OverrideSetting's slot %c index %d is not a slot row's: left", 'A' + k, at[k] ? *at[k] : -1);
            return;
        }
    }
    const unsigned marked = marked_slots(rb);
    std::string text;
    for (int k = 0; k < kCabinets; ++k) {
        const int v = view_index(*at[k], ((marked >> k) & 1u) != 0, true);
        text += strf("%s%c %d", text.empty() ? "" : ", ", 'A' + k, *at[k]);
        if (v == *at[k]) continue;
        text += strf(" -> %d", v);
        tl_override.push_back({ reinterpret_cast<uintptr_t>(ccp), reinterpret_cast<uintptr_t>(ov), k, *at[k] });
        *at[k] = v;
    }
    if (tell)
        logf("throw kd: Test Room: View Room Settings: its OverrideSetting at the opening: %s (the room marks %s, room 0x%08X; given back when the "
             "build is over)", text.c_str(), slot_letters(marked).c_str(), rb);
}

// Who sets View Room Settings' rows (the log only, 16 lines per opening; Wael 15/12 20:57: rows C, D found on our values at the
// save, the opening having left them on the game's): UIPartsTextList.SetFocusIndex (a set by code), AddSelectIndex /
// SubSelectIndex (the player's left / right). Each call of any text list: its `this` compared with the 4 rows, nothing else.
std::atomic<bool> g_rows_off{false};
template <int W> int pre_row(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (argc < 2 || g_rows_off.load(std::memory_order_relaxed)) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    static std::atomic<uint32_t> s_frame{0}, s_calls{0};   // a breaker: far more calls in a frame than any menu makes
    if (s_frame.exchange(g_frame, std::memory_order_relaxed) != g_frame) s_calls.store(0, std::memory_order_relaxed);
    if (s_calls.fetch_add(1, std::memory_order_relaxed) > 20000) {
        if (!g_rows_off.exchange(true)) logf("throw kd: Test Room: View Room Settings: the rows' log OFF (over 20000 text list calls in a frame)");
        return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    }
    const uintptr_t self = reinterpret_cast<uintptr_t>(argv[1]);
    int k = -1;
    for (int i = 0; i < kCabinets && self; ++i)
        if (g_rows[i].load(std::memory_order_relaxed) == self) k = i;
    if (k < 0 || !g_room_ready.load(std::memory_order_relaxed) || g_row_logs.fetch_add(1) >= 16) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    try {
        uint32_t rb = 0;
        Obj* tl = reinterpret_cast<Obj*>(argv[1]);
        if (!room_bits(rb) || !is_a(tl, R.text_list)) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
        const int before = text_index(tl), n = list_count(obj_at(tl, R.texts));
        const uint32_t since = g_frame - g_open_frame.load();
        if constexpr (W == 0)
            logf("throw kd: Test Room: View Room Settings: row %c SetFocusIndex(%d) (its list %d values, index %d before; frame +%u since the "
                 "opening%s)", 'A' + k, argc >= 3 ? static_cast<int32_t>(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(argv[2]))) : -1, n, before, since, tl_open > 0 ? ", inside its build" : "");
        else
            logf("throw kd: Test Room: View Room Settings: row %c %s (index %d before, its list %d values; frame +%u since the opening)", 'A' + k,
                 W == 1 ? "AddSelectIndex" : "SubSelectIndex", before, n, since);
    } catch (...) {}
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}

int pre_fill(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (tl_fill.size() > 16) tl_fill.clear();
    tl_fill.emplace_back();
    if (argc >= 3 && R.view_ok && room_on() && !g_closing.load(std::memory_order_relaxed)) {
        try { view_fill(reinterpret_cast<Obj*>(argv[1]), argv[2], tl_fill.back()); }
        catch (...) { room_off("an exception while View Room Settings' rows were set"); }
    }
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
void post_fill(void**, REFrameworkTypeDefinitionHandle, unsigned long long) {
    if (tl_fill.empty()) return;
    const FillCall c = tl_fill.back();
    tl_fill.pop_back();
    for (auto it = c.back.rbegin(); it != c.back.rend(); ++it) *it->first = it->second;   // the setting as the game had it
}
int pre_pattern(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (tl_pattern.size() > 16) tl_pattern.clear();
    tl_pattern.push_back(argc >= 2 && R.view_ok && room_on() ? reinterpret_cast<uintptr_t>(argv[1]) : 0);
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
void post_pattern(void**, REFrameworkTypeDefinitionHandle, unsigned long long) {
    if (tl_pattern.empty()) return;
    const uintptr_t mg = tl_pattern.back();
    tl_pattern.pop_back();
    if (!mg || !room_on() || g_closing.load(std::memory_order_relaxed)) return;
    try {
        uint32_t rb = 0;                              // Create Room (no room yet): its own path only (on_screen), as before
        if (room_bits(rb) && is_a(reinterpret_cast<Obj*>(mg), R.mode_group)) add_values_mg(reinterpret_cast<Obj*>(mg));
    } catch (...) { room_off("an exception while the room settings' rows were rebuilt"); }
}

// ---- hooks (any thread: each reads one flag first) ----
thread_local std::vector<uintptr_t> tl_ccp[3];      // InitControl, BeforeShowObject, SetDefaultSetting: their `this`
thread_local std::vector<uintptr_t> tl_save;        // GetCreateSetting's setting
struct TableCall { uintptr_t table; int64_t type; uint32_t booth; };
thread_local std::vector<TableCall> tl_table;

void on_screen(Obj* ccp, int which) {               // 0 InitControl, 1 BeforeShowObject, 2 SetDefaultSetting
    if (!is_a(ccp, R.ccp)) return;
    g_ccp.store(reinterpret_cast<uintptr_t>(ccp));
    if (which != 2) g_ccp_seq.fetch_add(1);
    // Wael 15/12, measured in game: the room settings screen builds its slot rows (SetMessageList, 3 values) and sets their
    // indexes inside these calls, so a value added here comes too late for the row's index (a slot set to 3 stayed on One on One
    // with its number 3). Inside a room (View Room Settings) the rows get our values and the room's marks while the game builds
    // them (ModeGroup.ChangePattern / SetSingleSetting: view_fill); nothing is set here.
    uint32_t rb = 0;
    if (room_bits(rb)) return;                       // inside a room: view_fill did it during the build
    add_values(ccp);
}
template <int I> int pre_screen(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    auto& st = tl_ccp[I];
    if (st.size() > 16) st.clear();
    st.push_back(argc >= 2 && room_on() ? reinterpret_cast<uintptr_t>(argv[1]) : 0);
    if constexpr (I != 2) {                          // BeforeShowObject / InitControl: the screen's own build (its rows filled inside)
        if (tl_open > 0 && g_frame - g_open_frame.load() > 1) {   // (a post never seen: not an opening any more)
            tl_open = 0;
            try { override_back(); } catch (...) { tl_override.clear(); }
        }
        if (tl_open++ == 0) {
            g_open_frame.store(g_frame);
            g_view_fills.store(0);
            if (argc >= 2 && R.view_ok && room_on() && !g_closing.load(std::memory_order_relaxed)) {
                try { override_set(reinterpret_cast<Obj*>(argv[1])); }
                catch (...) { room_off("an exception while View Room Settings' setting was read"); }
            }
        }
    }
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
template <int I> void post_screen(void**, REFrameworkTypeDefinitionHandle, unsigned long long) {
    bool built = false;                              // the screen's own build is over
    if constexpr (I != 2) built = tl_open > 0 && --tl_open == 0;
    if (built && !tl_override.empty()) {             // OverrideSetting as the game had it (before anything reads the rows)
        try { override_back(); } catch (...) { tl_override.clear(); }
    }
    auto& st = tl_ccp[I];
    if (st.empty()) return;
    const uintptr_t p = st.back();
    st.pop_back();
    if (!p || !room_on() || g_closing.load(std::memory_order_relaxed)) return;
    try {
        on_screen(reinterpret_cast<Obj*>(p), I);
        if (built) view_told(reinterpret_cast<Obj*>(p));
    } catch (...) { room_off("an exception on the room settings screen"); }
}
int pre_save(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (tl_save.size() > 16) tl_save.clear();
    tl_save.push_back(argc >= 3 && room_on() ? reinterpret_cast<uintptr_t>(argv[2]) : 0);
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
void post_save(void**, REFrameworkTypeDefinitionHandle, unsigned long long) {
    if (tl_save.empty()) return;
    const uintptr_t s = tl_save.back();
    tl_save.pop_back();
    if (!s || !room_on()) return;
    try { keep_slots(reinterpret_cast<Obj*>(s)); } catch (...) { room_off("an exception while the room settings were saved"); }
}
int pre_ticket(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (!room_on() || argc <= R.ticket_arg) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    try { on_ticket(reinterpret_cast<Obj*>(argv[R.ticket_arg])); } catch (...) { room_off("an exception in the room's ticket"); }
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
int pre_rule_change(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (!room_on() || argc < 3) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    try { on_rule_change(reinterpret_cast<Obj*>(argv[2])); } catch (...) { room_off("an exception in a room settings change"); }
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
int pre_table(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (tl_table.size() > 16) tl_table.clear();
    TableCall c{ 0, 0, 0 };
    if (argc >= 4 && room_on())
        c = { reinterpret_cast<uintptr_t>(argv[1]), static_cast<int64_t>(static_cast<int32_t>(reinterpret_cast<uintptr_t>(argv[2]))),
              static_cast<uint32_t>(reinterpret_cast<uintptr_t>(argv[3])) };
    tl_table.push_back(c);
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
void post_table(void**, REFrameworkTypeDefinitionHandle, unsigned long long) {
    if (tl_table.empty()) return;
    const TableCall c = tl_table.back();
    tl_table.pop_back();
    if (!c.table || !room_on() || g_closing.load(std::memory_order_relaxed)) return;
    try { on_table(reinterpret_cast<Obj*>(c.table), c.type, c.booth); } catch (...) { room_off("an exception in the lobby's table"); }
}

// =====================================================================================================================
// Throw Protection: the simulation's hook (the header)
// =====================================================================================================================
struct ProtTypes {
    bool ok = false;
    uint32_t o_cm = 0;                          // cPlayer.catch_muteki (SByte)
    uint32_t o_st = 0, o_st_old = 0;            // act_st, act_st_old
    int st_size = 0, st_old_size = 0;
    int getup = 35;                             // nBattle.ACT_ST.ID GETUP (read from the enum at install; 35 measured 15/12)
} PT;
std::atomic<uintptr_t> g_tp_pl[2];             // the battle's two fighters (the wake-ups counted per side; 2: another cPlayer)
std::atomic<uint32_t> g_tp_wakeups[3];
struct TpCall { uintptr_t self; int8_t before; bool active; };
thread_local std::vector<TpCall> tl_tp;

int64_t rd_int(uintptr_t a, int size) {
    if (size == 1) return rd<int8_t>(a);
    if (size == 2) return rd<int16_t>(a);
    return rd<int32_t>(a);
}
// act_st_set: catch_muteki before the call (the protection in force only)
int pre_tp(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (tl_tp.size() > 64) tl_tp.clear();          // (a post never called: the stack stays small)
    TpCall c{ 0, 0, false };
    if (g_tp.load(std::memory_order_relaxed) > 0 && argc >= 2 && argv[1]) {
        c.self = reinterpret_cast<uintptr_t>(argv[1]);
        c.active = true;
        c.before = rd<int8_t>(c.self + PT.o_cm);
    }
    tl_tp.push_back(c);
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
// act_st_set: a wake-up's end only (act_st_old GETUP, the game's 2 written by the free transition) gets P + kWakeUpExtra; every
// other transition is left as the game made it
void post_tp(void**, REFrameworkTypeDefinitionHandle, unsigned long long) {
    if (tl_tp.empty()) return;
    const TpCall c = tl_tp.back();
    tl_tp.pop_back();
    if (!c.active) return;
    const int old_st = static_cast<int>(rd_int(c.self + PT.o_st_old, PT.st_old_size));
    if (old_st != PT.getup) return;                 // not a wake-up's end: the game's own value
    const int new_st = static_cast<int>(rd_int(c.self + PT.o_st, PT.st_size));
    const int w = protection_write(c.before, rd<int8_t>(c.self + PT.o_cm), free_transition(old_st, new_st), g_tp.load(std::memory_order_relaxed));
    if (w < 0) return;
    *reinterpret_cast<int8_t*>(c.self + PT.o_cm) = static_cast<int8_t>(w);
    const int side = c.self == g_tp_pl[0].load(std::memory_order_relaxed) ? 0 : c.self == g_tp_pl[1].load(std::memory_order_relaxed) ? 1 : 2;
    g_tp_wakeups[side].fetch_add(1, std::memory_order_relaxed);
}

// The hook, once (install_hooks): a type, field or act_st_set missing: Throw Protection off, said once
void install_protection() {
    std::string why;
    if (!types()) why = g_bad.empty() ? "the battle's types" : g_bad;
    API::Field* cm = why.empty() ? rfld(T.cplayer, "catch_muteki", why, "System.SByte") : nullptr;
    API::Field* st = why.empty() ? rfld(T.cplayer, "act_st", why, "int") : nullptr;
    API::Field* st_old = why.empty() ? rfld(T.cplayer, "act_st_old", why, "int") : nullptr;
    if (why.empty() && !method_of(T.cplayer, "act_st_set", 1)) why = "nBattle.cPlayer.act_st_set missing";
    if (!why.empty()) { logf("throw kd: Throw Protection off: %s", why.c_str()); return; }
    PT.o_cm = cm->get_offset_from_base();
    PT.o_st = st->get_offset_from_base();
    PT.st_size = int_size(st->get_type());
    PT.o_st_old = st_old->get_offset_from_base();
    PT.st_old_size = int_size(st_old->get_type());
    // GETUP: the act_st enum's own constant (nBattle.ACT_ST.ID), else 35, the value the probe read during a wake-up on 15/12
    const char* getup_from = "35, measured (no GETUP in the act_st enum)";
    if (TD* e = st->get_type(); e && e->is_enum())
        if (API::Field* g = e->find_field("GETUP"); g && g->is_static())
            if (const void* d = g->get_init_data()) {
                const int sz = int_size(e);
                PT.getup = sz == 1 ? *static_cast<const int8_t*>(d) : sz == 2 ? *static_cast<const int16_t*>(d) : *static_cast<const int32_t*>(d);
                getup_from = "nBattle.ACT_ST.ID GETUP";
            }
    PT.ok = true;
    const int hooked = hook_all(T.cplayer, "act_st_set", pre_tp, post_tp);
    logf("throw kd: Throw Protection ready (cPlayer.catch_muteki +0x%X (measured +0x1F1), act_st +0x%X / act_st_old +0x%X, GETUP %d (%s); "
         "%d hook(s): act_st_set, the wake-up's end only)", PT.o_cm, PT.o_st, PT.o_st_old, PT.getup, getup_from, hooked);
}

// =====================================================================================================================
// Throw Distance: the release hook (the header)
// =====================================================================================================================
struct DistTypes {
    bool ok = false;
    uint32_t o_pos_x = 0, o_start_x = 0, o_root_x = 0;   // cWork.pos.x / start_pos.x / act_root.x (via.sfix: cm x 65536)
    uint32_t o_dest_x = 0, o_time = 0;                   // cPlayer.damage_info.dest.x (Int16, cm), .time (Byte)
    int dest_size = 0, time_size = 0;
    uint32_t o_rl = 0;                                   // cPlayer.rl_dir (facing right)
    Method* range_ck = nullptr;                          // cPlayer.pl_range_ck_imm(): the wall check now, how far it moved x
    // the stage wall, for a flight's split (optional: without them a flight carries the whole X, lost past the wall)
    bool wall_ok = false;
    uint32_t o_cam = 0;                                  // cPlayer.mpCamera (nBattle.cCameraWork)
    uint32_t o_lim_l = 0, o_lim_r = 0;                   // cCameraWork.scr_limit_l / scr_limit_r (Int32, whole units: the stage's ends)
    API::Field* f_body = nullptr;                        // nBattle.Consts.PL_BODY_RANGE (a static via.sfix; 35.0 when unread)
    std::atomic<uintptr_t> body_slot{ 0 };
    uint32_t o_speed_x = 0;                              // cWork.speed.x (the thrower's for Attr1 0x1000; the victim's flight in the check)
    uint32_t o_attr1 = 0;                                // HIT_DT.Attr1 (the side's rule; 0 size: unknown, the positions)
    int attr1_size = 0;
    // the check of an extended flight (the log only)
    bool check_ok = false;
    uint32_t o_dmg_type = 0;                             // cPlayer.damage_type
    int dmg_type_size = 0, nage_butt = 21;               // CharacterAsset.DamageType NAGE_BUTT (21 in the engine port)
    uint32_t o_r2 = 0;                                   // cWork.routine_2
    int r2_size = 0;
    uint32_t o_scr_time = 0;                             // cPlayer.scr_hosei_time (SByte; > 0: pl_range_ck skips the fighter)
    bool has_scr_time = false;
    // the thrower's slide over the flight (optional: without them the give moves the thrower at once at the release)
    bool slide_ok = false;
    uint32_t o_dmg_dt = 0;                               // cPlayer.pDmgHitDT (the hit the fighter takes: one of our release rows)
    uint32_t o_hit_dx = 0, o_hit_dy = 0, o_hit_mt = 0;   // HIT_DT.MoveDest.x / .y (Int16), MoveTime (the row's own, the knockdown's if patched)
    int mt_size = 0;
    // the body push of the rest of the throw (optional: without them the thrower's own walk into a cornered victim is not taken back)
    bool push_ok = false;
    uint32_t o_old_x = 0;                                // cWork.pos_old.x (the push box is widened over the frame's move from it)
    uint32_t o_r1 = 0;                                   // cWork.routine_1 (1: the thrower still in its throw's action)
    int r1_size = 0;
    uint32_t o_attr0 = 0;                                // HIT_DT.Attr0 (bit 3: the flight bounces off the floor, which rewrites dest)
    int attr0_size = 0;
} DT;
enum DistKind : uint8_t { kDsFlight, kDsMove, kDsWall, kDsKinds };
std::atomic<uint32_t> g_ds_count[3][kDsKinds];          // per victim side (2: another), per kind
struct DistCall { uintptr_t self, dt; bool active; };
thread_local std::vector<DistCall> tl_ds;

void move_x(uintptr_t w, int32_t d) {                    // a fighter's x and the two the game keeps with it, by d
    *reinterpret_cast<int32_t*>(w + DT.o_pos_x) += d;
    *reinterpret_cast<int32_t*>(w + DT.o_start_x) += d;
    *reinterpret_cast<int32_t*>(w + DT.o_root_x) += d;
}
// The game's wall check of a fighter now (it moves pos.x itself): how far; its start_pos / act_root follow
int32_t wall_check(uintptr_t w) {
    const Ret r = call(DT.range_ck, reinterpret_cast<Obj*>(w));
    const int32_t corr = r.exception_thrown ? 0 : static_cast<int32_t>(r.dword);
    *reinterpret_cast<int32_t*>(w + DT.o_start_x) += corr;
    *reinterpret_cast<int32_t*>(w + DT.o_root_x) += corr;
    return corr;
}
int cmr(int64_t v) { return static_cast<int>((v >= 0 ? v + 32768 : v - 32768) / 65536); }   // sfix -> cm, rounded
// The side the release sends the victim (release_dir: the hit's Attr1 rule, the thrower's facing)
int flight_side(uintptr_t dt, uintptr_t thrower, int32_t ax, int32_t vx) {
    int64_t attr1 = -1;
    if (DT.attr1_size == 4) attr1 = rd<uint32_t>(dt + DT.o_attr1);
    else if (DT.attr1_size == 2) attr1 = rd<uint16_t>(dt + DT.o_attr1);
    else if (DT.attr1_size == 1) attr1 = rd<uint8_t>(dt + DT.o_attr1);
    const int32_t sp = DT.o_speed_x ? rd<int32_t>(thrower + DT.o_speed_x) : 0;
    return release_dir(attr1, ax, vx, sp, rd<uint8_t>(thrower + DT.o_rl) != 0);
}
int64_t body_range() {                                   // Consts.PL_BODY_RANGE (its storage asked until the game made it)
    uintptr_t s = DT.body_slot.load(std::memory_order_relaxed);
    if (!s && DT.f_body) {
        s = reinterpret_cast<uintptr_t>(DT.f_body->get_data_raw(nullptr, false));
        DT.body_slot.store(s, std::memory_order_relaxed);
    }
    const int32_t v = s ? rd<int32_t>(s) : 0;
    return v > 0 && v <= 100 * 65536 ? v : 35 * 65536;
}
// The stage wall on the flight's side, from the victim's camera (false: not known)
bool wall_of(uintptr_t victim, int dir, int64_t& wall) {
    if (!DT.wall_ok || !dir) return false;
    const uintptr_t cam = rd<uintptr_t>(victim + DT.o_cam);
    if (!cam) return false;
    const int32_t lim = rd<int32_t>(cam + (dir > 0 ? DT.o_lim_r : DT.o_lim_l));
    if ((dir > 0 && lim <= 0) || (dir < 0 && lim >= 0)) return false;   // not a stage's end (a camera not set up)
    wall = stage_wall(lim, dir, body_range());
    return true;
}

// The check of an extended flight (Wael's corner test of f5e69a4; the log only: nothing here changes the battle). From the release
// to kWatchAfter frames after the landing, told once in one line. The hook on pl_range_ck_body counts its calls on the victim, the
// states it saw them in (damage_type / routine_2), what each moved the victim back (the wall's refusal) and the thrower (the
// game's HoseiSub); the frames (step) count the flight, the frames the screen check skips the victim (scr_hosei_time > 0), how far
// past the wall it went, the flight's real side, and the thrower's whole move, ours and the game's.
constexpr int kWatchAfter = 30, kWatchMax = 240, kWatchTold = 12, kWatchStates = 6;
struct FlightWatch {
    std::mutex m;
    std::atomic<uintptr_t> victim{ 0 }, thrower{ 0 };
    int vside = 0, side = 0, x = 0, game = 0, time = 0, take = 0, give = 0, dir = 0;
    bool walled = false, hook_now = false;
    int64_t wall = 0, past = 0;
    int32_t v0 = 0, t0 = 0, moved = 0, v_land = 0, t_land = 0, v_pre = 0;   // v_pre: the victim's x on the frame before the flight's first
    int frames = 0, flight = 0, skipped = 0, after = -1, hook_frames = 0, sp_with = 0, sp_against = 0;
    int slide_frames = 0;                // the frames our slide moved the thrower (MoveAfter), and by how much (sfix)
    int64_t slid = 0, slid_land = 0;     // (and by the landing)
    int before = 0, t_r1_land = -1;      // the frames before the flight (the release, its hit stop); the thrower's routine_1 at the landing
    int first = 0;                       // the slide's first frame: 1 told before / after our move, 2 its next MoveAfter too
    int32_t f_before[3] = {}, f_after[3] = {}, f_next[3] = {};   // the thrower's pos / start_pos / act_root .x there
    int vp_frames = 0, vp_flight = 0;    // the body push that saw the thrower where it would stand without our move (pl_body_range)
    int64_t vp_pushed = 0, vp_max = 0;   // what that push moved it away from the victim, the largest shift
    uint32_t calls = 0;
    int64_t refused_flight = 0, refused_after = 0, drag = 0;
    struct State { int type, r2; uint32_t n; } st[kWatchStates];
    int nst = 0;
    uint32_t st_more = 0;
} g_watch[2];
std::atomic<int> g_watch_told{ 0 };

// One line, then the watch is free (its lock held)
void watch_tell(FlightWatch& w, const char* end) {
    const uintptr_t v = w.victim.load(std::memory_order_relaxed), t = w.thrower.load(std::memory_order_relaxed);
    w.victim.store(0);
    w.thrower.store(0);
    const int told = g_watch_told.fetch_add(1);
    if (told > kWatchTold) return;
    if (told == kWatchTold) { logf("throw kd: Throw Distance check: %d flights told this battle, the next ones not", kWatchTold); return; }
    const int32_t v_end = v ? rd<int32_t>(v + DT.o_pos_x) : 0, t_end = t ? rd<int32_t>(t + DT.o_pos_x) : 0;
    const int away = cmr(static_cast<int64_t>(w.t0 - t_end) * w.dir), ours = cmr(-(static_cast<int64_t>(w.moved) + w.slid) * w.dir);
    const std::string how = w.slide_frames ? strf("over %d frames", w.slide_frames) : std::string("at the release");
    const int by_land = w.after >= 0 ? cmr(static_cast<int64_t>(w.t0 - w.t_land) * w.dir) : away;
    const int ours_land = w.after >= 0 ? cmr(-(static_cast<int64_t>(w.moved) + w.slid_land) * w.dir) : ours;
    auto xyz = [](const int32_t* a) { return strf("%.1f / %.1f / %.1f", a[0] / 65536.0, a[1] / 65536.0, a[2] / 65536.0); };
    const std::string firsttxt = !w.first ? std::string("no slide frame")
        : strf("the slide's first frame: P%d's x (pos / start_pos / act_root) %s cm before our move, %s after, %s at its next MoveAfter", w.side + 1,
               xyz(w.f_before).c_str(), xyz(w.f_after).c_str(), w.first > 1 ? xyz(w.f_next).c_str() : "not seen");
    const std::string pushtxt = !DT.push_ok ? std::string("the body push not followed")
        : strf("the body push saw P%d up to %d cm nearer on %d frame(s) (%d in the flight) and pushed it %d cm back", w.side + 1, cmr(w.vp_max),
               w.vp_frames, w.vp_flight, cmr(w.vp_pushed));
    std::string states;
    for (int k = 0; k < w.nst; ++k) states += strf("%s%d/%d x%u", k ? ", " : "", w.st[k].type, w.st[k].r2, w.st[k].n);
    if (w.st_more) states += strf(", others x%u", w.st_more);
    if (states.empty()) states = "none";
    const std::string sidetxt = w.sp_against ? strf("side %+d, but the flight went the other way %d frame(s)", w.dir, w.sp_against)
                                : w.sp_with ? strf("side %+d, as the flight went", w.dir) : strf("side %+d, the flight's speed not seen", w.dir);
    // the flight's own travel: from the frame before its first (else the release) to the landing (else now), less the game's own
    const double more = (static_cast<double>((static_cast<int64_t>(w.after >= 0 ? w.v_land : v_end) - w.v_pre) * w.dir) -
                         static_cast<double>(flight_travel(w.game, w.time))) / 65536.0;
    const std::string walltxt = !w.walled ? std::string("the wall not known")
                                : w.frames ? strf("the wall %d cm, at most %d cm past it", cmr(w.wall), cmr(w.past)) : strf("the wall %d cm", cmr(w.wall));
    logf("throw kd: Throw Distance check, P%d's flight (+%d cm, the game's %d cm over %d F, %s): x %d cm at the release, %d at the landing, "
         "%d at the end (%s); dest.x +%d for the %d, the flight travelled %.1f cm more than the game's (asked %d), P%d moved %d cm back %s; "
         "%d frame(s) watched (before the flight %d, flight %d, "
         "scr_hosei_time > 0 in %d); pl_range_ck_body on P%d: %u call(s) in %d frame(s), damage_type/routine_2 %s; the game refused %d cm "
         "(flight %d, after %d); P%d (the thrower) moved %d cm away in all, %d by the landing (ours %d by then, of %d): ours %d, the game's %d "
         "(its drag in P%d's checks %d); %s; P%d's routine_1 at the landing %d; %s%s%s",
         w.vside + 1, w.x, w.game, w.time, sidetxt.c_str(), cmr(w.v0), w.after >= 0 ? cmr(w.v_land) : cmr(v_end), cmr(v_end), walltxt.c_str(),
         w.take, w.x, more, w.x, w.side + 1, ours, how.c_str(), w.frames, w.before, w.flight, w.skipped, w.vside + 1, w.calls, w.hook_frames, states.c_str(),
         cmr(w.refused_flight + w.refused_after), cmr(w.refused_flight), cmr(w.refused_after), w.side + 1, away, by_land, ours_land, ours, ours,
         away - ours, w.vside + 1, cmr(w.drag), pushtxt.c_str(), w.side + 1, w.t_r1_land, firsttxt.c_str(), *end ? "; " : "", end);
}
// The release of an extended flight: its watch starts (a watch still open on that victim is told first)
void watch_start(uintptr_t victim, uintptr_t thrower, int vside, int side, int x, int game, int time, FlightSplit s, int dir,
                 bool walled, int64_t wall, int32_t v0, int32_t t0, int32_t moved) {
    if (!DT.check_ok || vside > 1) return;
    FlightWatch& w = g_watch[vside];
    std::lock_guard<std::mutex> lk(w.m);
    if (w.victim.load()) watch_tell(w, "another release came before its end");
    w.vside = vside; w.side = side; w.x = x; w.game = game; w.time = time; w.take = s.take; w.give = s.give; w.dir = dir;
    w.walled = walled; w.wall = wall; w.past = INT64_MIN / 4; w.hook_now = false;
    w.v0 = v0; w.t0 = t0; w.moved = moved; w.v_land = 0; w.t_land = 0; w.v_pre = v0;
    w.frames = 0; w.flight = 0; w.skipped = 0; w.after = -1; w.hook_frames = 0; w.sp_with = 0; w.sp_against = 0;
    w.slide_frames = 0; w.slid = 0; w.slid_land = 0; w.before = 0; w.t_r1_land = -1; w.first = 0;
    w.vp_frames = 0; w.vp_flight = 0; w.vp_pushed = 0; w.vp_max = 0;
    w.calls = 0; w.refused_flight = 0; w.refused_after = 0; w.drag = 0; w.nst = 0; w.st_more = 0;
    w.thrower.store(thrower);
    w.victim.store(victim);
}
// The frame (game thread): each watched flight's state, told once it has landed kWatchAfter frames ago
void watch_frame(const Battle& b) {
    for (FlightWatch& w : g_watch) {
        const uintptr_t v = w.victim.load(std::memory_order_relaxed);
        if (!v) continue;
        std::lock_guard<std::mutex> lk(w.m);
        if (w.victim.load() != v) continue;
        if (v != b.pl[0] && v != b.pl[1]) { watch_tell(w, "the battle ended before its end"); continue; }
        ++w.frames;
        if (w.hook_now) { ++w.hook_frames; w.hook_now = false; }
        const int r2 = static_cast<int>(rd_int(v + DT.o_r2, DT.r2_size));
        const int32_t vx = rd<int32_t>(v + DT.o_pos_x);
        // flying: routine_2 1 (dm_buttobi's flight); before it: the countdown untouched (the release, its hit stop); else landed. Not the
        // damage_type: the neutral throws' flight reads 13 (BUTT_TATANE), not NAGE_BUTT (the check line on 15/12: "13/1 x19")
        const int left = static_cast<int>(rd_int(v + DT.o_time, DT.time_size));
        if (w.after < 0 && r2 == 1) {
            ++w.flight;
            if (DT.has_scr_time && rd<int8_t>(v + DT.o_scr_time) > 0) ++w.skipped;
            const int32_t sp = DT.o_speed_x ? rd<int32_t>(v + DT.o_speed_x) : 0;
            if (sp) ++((sp > 0) == (w.dir > 0) ? w.sp_with : w.sp_against);
        } else if (w.after < 0 && left >= w.time) {
            ++w.before;
            w.v_pre = vx;
        } else if (w.after < 0) {
            w.after = 0;
            w.v_land = vx;
            const uintptr_t t = w.thrower.load();
            w.t_land = t ? rd<int32_t>(t + DT.o_pos_x) : 0;
            w.slid_land = w.slid;
            w.t_r1_land = t && DT.r1_size ? static_cast<int>(rd_int(t + DT.o_r1, DT.r1_size)) : -1;
        } else {
            ++w.after;
        }
        if (w.walled) w.past = std::max(w.past, (static_cast<int64_t>(vx) - w.wall) * w.dir);
        if (w.after >= kWatchAfter) watch_tell(w, "");
        else if (w.frames >= kWatchMax) watch_tell(w, strf("watched %d frames without the landing's end", kWatchMax).c_str());
    }
}

// Whether a release row's flight slides the thrower (flight_slides on the row's own values; the release and post_ma ask the same)
bool slide_of(uintptr_t dt) {
    return DT.slide_ok && dt && flight_slides(rd<int16_t>(dt + DT.o_hit_dx), rd<int16_t>(dt + DT.o_hit_dy), static_cast<int>(rd_int(dt + DT.o_hit_mt, DT.mt_size)));
}
// cPlayer.MoveAfter, after the fighter `this` has had its MoveAfter: when `this` flies in a flight we split that slides, its
// thrower takes this frame's share of the give (slide_share), away from the victim, then its own wall check. sPlayer.move_player
// calls MoveAfter player by player after Move4_4, the parallel step where each fighter's state function moves it (the victim's
// flight, the thrower's throw): both have moved, and no other fighter runs meanwhile. Everything is read from the frame's state:
// X (the gate), the victim's damage_type / routine_2 / pDmgHitDT / damage_info (dest.x, the countdown time) / speed.x (the
// flight's side), the row's MoveDest / MoveTime; nothing is kept between frames (a frame run again gives the same share).
struct MoveAfterCall { uintptr_t self; bool active; };
thread_local std::vector<MoveAfterCall> tl_ma;
void read_x3(uintptr_t w, int32_t* a) { a[0] = rd<int32_t>(w + DT.o_pos_x); a[1] = rd<int32_t>(w + DT.o_start_x); a[2] = rd<int32_t>(w + DT.o_root_x); }
int pre_ma(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (tl_ma.size() > 32) tl_ma.clear();
    MoveAfterCall c{ 0, false };
    if (g_dist.load(std::memory_order_relaxed) > 0 && argc >= 2 && argv[1]) c = { reinterpret_cast<uintptr_t>(argv[1]), true };
    tl_ma.push_back(c);
    if (c.active && DT.check_ok)                          // (the log only: the thrower's x at its MoveAfter after the slide's first frame)
        for (FlightWatch& w : g_watch) {
            if (w.thrower.load(std::memory_order_relaxed) != c.self) continue;
            std::lock_guard<std::mutex> lk(w.m);
            if (w.thrower.load() != c.self || w.first != 1) continue;
            read_x3(c.self, w.f_next);
            w.first = 2;
        }
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
void post_ma(void**, REFrameworkTypeDefinitionHandle, unsigned long long) {
    if (tl_ma.empty()) return;
    const MoveAfterCall c = tl_ma.back();
    tl_ma.pop_back();
    if (!c.active) return;
    const uintptr_t v = c.self;
    // flying: routine_2 1 with our release row and its countdown running (slide_share gives 0 outside 1 .. MoveTime - 1). Not the
    // damage_type: the neutral throws' flight reads 13 there, not NAGE_BUTT (the check line on 15/12: "13/1 x19")
    if (rd_int(v + DT.o_r2, DT.r2_size) != 1) return;
    const uintptr_t dt = rd<uintptr_t>(v + DT.o_dmg_dt);
    const int side = thrower_side(v, dt);
    if (side < 0 || !slide_of(dt)) return;               // not a neutral throw's release, or a flight that does not slide
    const uintptr_t thrower = g_fighter[side].load(std::memory_order_relaxed);
    if (!thrower || thrower == v) return;
    const int give = flight_give(static_cast<int>(rd_int(v + DT.o_dest_x, DT.dest_size)), rd<int16_t>(dt + DT.o_hit_dx), g_dist.load(std::memory_order_relaxed));
    if (give <= 0) return;                               // mid-screen (take X): nothing; not a flight we split: nothing
    const int64_t share = slide_share(static_cast<int64_t>(give) * 65536, static_cast<int>(rd_int(dt + DT.o_hit_mt, DT.mt_size)),
                                      static_cast<int>(rd_int(v + DT.o_time, DT.time_size)));
    const int32_t sp = rd<int32_t>(v + DT.o_speed_x);
    const int dir = sp > 0 ? 1 : sp < 0 ? -1 : 0;
    if (!share || !dir) return;
    const int32_t back = static_cast<int32_t>(-dir * share);
    int32_t before[3];
    read_x3(thrower, before);
    move_x(thrower, back);                                // as the game moves a fighter (pos, start_pos, act_root)
    const int32_t moved = back + wall_check(thrower);
    const int vside = v == g_fighter[0].load(std::memory_order_relaxed) ? 0 : v == g_fighter[1].load(std::memory_order_relaxed) ? 1 : 2;
    if (vside > 1) return;
    FlightWatch& w = g_watch[vside];                      // (the log only)
    std::lock_guard<std::mutex> lk(w.m);
    if (w.victim.load() != v) return;
    if (!w.slide_frames) {                                // the first frame: the thrower's x before / after our move (and its next MoveAfter)
        std::memcpy(w.f_before, before, sizeof before);
        read_x3(thrower, w.f_after);
        w.first = 1;
    }
    w.slid += moved;
    ++w.slide_frames;
}

void on_release(uintptr_t victim, uintptr_t dt, int side, int x) {
    const uintptr_t thrower = g_fighter[side].load(std::memory_order_relaxed);
    if (!thrower || thrower == victim) return;
    const int vside = victim == g_fighter[0].load(std::memory_order_relaxed) ? 0 : victim == g_fighter[1].load(std::memory_order_relaxed) ? 1 : 2;
    const int time = static_cast<int>(rd_int(victim + DT.o_time, DT.time_size));
    const int dest = static_cast<int>(rd_int(victim + DT.o_dest_x, DT.dest_size));
    const int32_t vx = rd<int32_t>(victim + DT.o_pos_x), ax = rd<int32_t>(thrower + DT.o_pos_x);
    if (time >= kFlightMinTime && dest >= 0) {
        // A real flight: X more, the game's own flight, when all of it ends before the stage wall (the game does not hold a thrown
        // victim at the wall while it flies: what it carries past the wall is lost); else the flight stays the game's and the whole
        // X moves the thrower back, away from the victim (pl_catch_out's rule: the wall's refusal of one moves the other), then the
        // thrower's own wall check: over the flight's frames when it slides (post_ma, after both fighters' moves), else now
        const int dir = flight_side(dt, thrower, ax, vx);
        int64_t wall = 0;
        const bool walled = wall_of(victim, dir, wall);
        const FlightSplit s = walled ? flight_split(vx, dir, dest, x, wall, time) : FlightSplit{ x, 0 };
        const int now = flight_dest(dest, s.take);
        *reinterpret_cast<int16_t*>(victim + DT.o_dest_x) = static_cast<int16_t>(now);
        const bool slides = slide_of(dt);
        int32_t moved = 0;
        if (s.give > 0 && !slides) {
            const int32_t back = -dir * s.give * 65536;
            move_x(thrower, back);
            moved = back + wall_check(thrower);
        }
        g_ds_count[vside][s.give > 0 ? kDsWall : kDsFlight].fetch_add(1, std::memory_order_relaxed);
        const int carry = flight_carry(dest, x, time);       // what dest.x would carry mid-screen (the corner's test is on it too)
        const double past = static_cast<double>((vx + static_cast<int64_t>(dir) * flight_travel(dest + carry, time) - wall) * dir) / 65536.0;
        if (s.give > 0 && slides)
            logf("throw kd: Throw Distance: P%d's flight meets the wall (+%d cm would end %.1f cm past it): it stays the game's %d cm over %d frames "
                 "(%.1f cm moved), P%d (the thrower) slides the whole %d cm back over %d frames", vside + 1, x, past, dest, time,
                 static_cast<double>(flight_travel(dest, time)) / 65536.0, side + 1, s.give, time - 1);
        else if (s.give > 0)
            logf("throw kd: Throw Distance: P%d's flight meets the wall (+%d cm would end %.1f cm past it): it stays the game's %d cm over %d frames, "
                 "P%d (the thrower) moved %d cm back at the release%s", vside + 1, x, past, dest, time, side + 1, cmr(-static_cast<int64_t>(moved) * dir),
                 DT.slide_ok ? " (not an arc: no slide)" : "");
        else
            logf("throw kd: Throw Distance: P%d thrown %d cm further by its flight: dest.x %d -> %d cm (Int16, whole cm) over %d frames moves "
                 "%.2f cm more than the game's (%+.2f, the nearest the field allows)%s", vside + 1, x, dest, now, time,
                 static_cast<double>(flight_extra(dest, now - dest, time)) / 65536.0,
                 static_cast<double>(flight_extra(dest, now - dest, time) - static_cast<int64_t>(x) * 65536) / 65536.0,
                 walled ? "" : " (the stage wall not known: in the corner it can be lost)");
        watch_start(victim, thrower, vside, side, x, dest, time, s, dir, walled, wall, vx, ax, moved);
        return;
    }
    const int dir = vx > ax ? 1 : vx < ax ? -1 : (rd<uint8_t>(thrower + DT.o_rl) ? 1 : -1);
    const int32_t push = static_cast<int32_t>(x) * 65536 * dir;
    move_x(victim, push);
    const int32_t thrower_x0 = rd<int32_t>(thrower + DT.o_pos_x);
    const int32_t corr = wall_check(victim);
    const bool game_moved_thrower = rd<int32_t>(thrower + DT.o_pos_x) != thrower_x0;   // (a throw's own correction: HoseiSub)
    const WallSplit w = wall_split(push, corr);
    int32_t moved = 0;
    if (game_moved_thrower) {
        moved = rd<int32_t>(thrower + DT.o_pos_x) - thrower_x0;
    } else if (w.thrower != 0) {                          // the wall refused part of the push: the thrower takes it (pl_catch_out's rule)
        move_x(thrower, static_cast<int32_t>(w.thrower));
        moved = static_cast<int32_t>(w.thrower) + wall_check(thrower);
    }
    g_ds_count[vside][w.thrower != 0 ? kDsWall : kDsMove].fetch_add(1, std::memory_order_relaxed);
    if (w.thrower == 0)
        logf("throw kd: Throw Distance: P%d moved %d cm at the release", vside + 1, static_cast<int>(w.victim / 65536 * dir));
    else
        logf("throw kd: Throw Distance: P%d moved %d cm at the release (the wall refused %d cm: P%d, the thrower, moved %d cm back%s)", vside + 1,
             static_cast<int>(w.victim / 65536 * dir), static_cast<int>(-w.thrower / 65536 * dir), side + 1,
             static_cast<int>(-static_cast<int64_t>(moved) / 65536 * dir), game_moved_thrower ? ", by the game's own throw correction" : "");
}
int pre_ds(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (tl_ds.size() > 32) tl_ds.clear();
    DistCall c{ 0, 0, false };
    if (g_dist.load(std::memory_order_relaxed) > 0 && argc >= 3 && argv[1] && argv[2])
        c = { reinterpret_cast<uintptr_t>(argv[1]), reinterpret_cast<uintptr_t>(argv[2]), true };
    tl_ds.push_back(c);
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
void post_ds(void**, REFrameworkTypeDefinitionHandle, unsigned long long) {
    if (tl_ds.empty()) return;
    const DistCall c = tl_ds.back();
    tl_ds.pop_back();
    if (!c.active) return;
    const int side = thrower_side(c.self, c.dt);
    if (side < 0) return;                            // not a neutral throw's release
    const int x = g_dist.load(std::memory_order_relaxed);
    if (x > 0) on_release(c.self, c.dt, side, x);
}

// pl_range_ck_body around a watched victim (the check only: read, never written)
struct RangeCall { uintptr_t self, thrower; int32_t x0, t0; int w, type, r2; };
thread_local std::vector<RangeCall> tl_rg;
int pre_rg(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (tl_rg.size() > 32) tl_rg.clear();
    RangeCall c{ 0, 0, 0, 0, -1, 0, 0 };
    if (argc >= 2 && argv[1]) {
        const uintptr_t self = reinterpret_cast<uintptr_t>(argv[1]);
        for (int k = 0; k < 2; ++k) {
            if (g_watch[k].victim.load(std::memory_order_relaxed) != self) continue;
            const uintptr_t t = g_watch[k].thrower.load(std::memory_order_relaxed);
            c = { self, t, rd<int32_t>(self + DT.o_pos_x), t ? rd<int32_t>(t + DT.o_pos_x) : 0, k,
                  static_cast<int>(rd_int(self + DT.o_dmg_type, DT.dmg_type_size)), static_cast<int>(rd_int(self + DT.o_r2, DT.r2_size)) };
            break;
        }
    }
    tl_rg.push_back(c);
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
void post_rg(void**, REFrameworkTypeDefinitionHandle, unsigned long long) {
    if (tl_rg.empty()) return;
    const RangeCall c = tl_rg.back();
    tl_rg.pop_back();
    if (c.w < 0) return;
    const int32_t corr = rd<int32_t>(c.self + DT.o_pos_x) - c.x0;
    const int32_t drag = c.thrower ? rd<int32_t>(c.thrower + DT.o_pos_x) - c.t0 : 0;
    FlightWatch& w = g_watch[c.w];
    std::lock_guard<std::mutex> lk(w.m);
    if (w.victim.load() != c.self) return;
    ++w.calls;
    w.hook_now = true;
    int k = 0;
    while (k < w.nst && (w.st[k].type != c.type || w.st[k].r2 != c.r2)) ++k;
    if (k < w.nst) ++w.st[k].n;
    else if (w.nst < kWatchStates) w.st[w.nst++] = { c.type, c.r2, 1 };
    else ++w.st_more;
    const int64_t refused = -static_cast<int64_t>(corr) * w.dir;   // moved back against the flight's side: the wall's refusal
    if (refused > 0) (c.r2 == 1 ? w.refused_flight : w.refused_after) += refused;
    w.drag += -static_cast<int64_t>(drag) * w.dir;                // the thrower moved away from the victim by the game in this check
}

// The body push of the rest of the throw (Wael's corner test of 909d4df: "P1 moved 100 cm back over 18 frames ... 54 cm away in all:
// ours 100, the game's -46"). Our slide held all through the flight; what took 46 cm back is the thrower's own walk: Ryu's forward
// throw (action 720) steps 68 cm towards the victim after the release (its PlaceKey: 46 cm by the watch's end, frames 54 -> 84),
// which at Game the cornered victim's push box takes back (sPlayer::pl_body_range: the push of the pair, the one at the screen's
// limit put back and the other moved as much, body_limit_l / r), so Ryu ends glued; with our slide he walked into empty space.
// So, while the rest of the throw runs, the game's own push sees the thrower at its Game distance from the victim: in
// pl_body_range (move_mid, once a frame after every fighter's MoveAfter: both fighters have moved), the thrower is put that far
// towards the victim (our move so far; once landed, the whole X the release added: push_shift) (pos, start_pos, act_root; pos_old
// by the frame before's, the push box is widened over the frame's move from it), the game pushes, then the shift is taken off. Its
// walk into the corner is taken back as at Game and the gap ends the game's + X. Everything from the frame's state: X, the victim's release row (pDmgHitDT, held by its opponent's rows), dest.x /
// countdown / routine_2, the row's MoveDest / MoveTime / Attr0, the thrower's routine_1, the two x; nothing kept between frames
// (push_shift; the pre -> post pair is one call). Mid-screen (give 0): nothing.
struct PushView { uintptr_t v = 0, t = 0; int vside = 0, dir = 0; int32_t now = 0, prev = 0, x0 = 0; bool flying = false; };
bool push_view(int vs, int x, PushView& p) {
    const uintptr_t v = g_fighter[vs].load(std::memory_order_relaxed), t = g_fighter[1 - vs].load(std::memory_order_relaxed);
    if (!v || !t || v == t) return false;
    if (rd_int(t + DT.o_r1, DT.r1_size) != 1) return false;          // the thrower has left its throw's action
    if (rd_int(v + DT.o_r1, DT.r1_size) == 2) return false;          // the victim is held again (another throw)
    const uintptr_t dt = rd<uintptr_t>(v + DT.o_dmg_dt);
    if (!dt || !holds_row(1 - vs, dt)) return false;                 // not the thrower's neutral release row
    const int game = rd<int16_t>(dt + DT.o_hit_dx), mt = static_cast<int>(rd_int(dt + DT.o_hit_mt, DT.mt_size));
    if (game < 0 || mt < kFlightMinTime) return false;               // not a flight the release splits
    const int give = flight_give(static_cast<int>(rd_int(v + DT.o_dest_x, DT.dest_size)), game, x);
    if (give <= 0) return false;                                     // mid-screen (take X), or not a flight we split
    const bool flying = rd_int(v + DT.o_r2, DT.r2_size) == 1;
    if (!flying && (rd_int(dt + DT.o_attr0, DT.attr0_size) & 8)) return false;   // a floor bounce rewrites dest.x: past the flight, not ours
    const PushShift sh = push_shift(static_cast<int64_t>(give) * 65536, static_cast<int64_t>(x - give) * 65536, mt,
                                    static_cast<int>(rd_int(v + DT.o_time, DT.time_size)), flying, slide_of(dt));
    if (!sh.now && !sh.prev) return false;
    const int32_t vx = rd<int32_t>(v + DT.o_pos_x), tx = rd<int32_t>(t + DT.o_pos_x);
    const int dir = vx > tx ? 1 : vx < tx ? -1 : 0;                  // towards the victim
    if (!dir || static_cast<int64_t>(vx - tx) * dir <= sh.now) return false;   // seen on or past the victim: not a distance the game had
    if (flying) {                                                    // our slide's side (post_ma: against the victim's speed) must agree
        const int32_t sp = rd<int32_t>(v + DT.o_speed_x);
        if (sp && (sp > 0 ? 1 : -1) != dir) return false;
    }
    p.v = v; p.t = t; p.vside = vs; p.dir = dir; p.flying = flying;
    p.now = static_cast<int32_t>(sh.now);
    p.prev = static_cast<int32_t>(sh.prev);
    return true;
}
struct BodyCall { PushView p[2]; int n = 0; };
thread_local std::vector<BodyCall> tl_br;
int pre_br(int, void**, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (tl_br.size() > 8) tl_br.clear();
    BodyCall c;
    const int x = g_dist.load(std::memory_order_relaxed);
    if (x > 0 && DT.push_ok)
        for (int vs = 0; vs < 2; ++vs) {
            PushView p;
            if (!push_view(vs, x, p)) continue;
            move_x(p.t, p.dir * p.now);                              // where it would stand without our move
            *reinterpret_cast<int32_t*>(p.t + DT.o_old_x) += p.dir * p.prev;
            p.x0 = rd<int32_t>(p.t + DT.o_pos_x);
            c.p[c.n++] = p;
        }
    tl_br.push_back(c);
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
void post_br(void**, REFrameworkTypeDefinitionHandle, unsigned long long) {
    if (tl_br.empty()) return;
    const BodyCall c = tl_br.back();
    tl_br.pop_back();
    for (int k = 0; k < c.n; ++k) {
        const PushView& p = c.p[k];
        const int32_t pushed = rd<int32_t>(p.t + DT.o_pos_x) - p.x0;  // the game's push on it, as it saw it
        move_x(p.t, -p.dir * p.now);                                 // our move back on
        *reinterpret_cast<int32_t*>(p.t + DT.o_old_x) -= p.dir * p.prev;
        FlightWatch& w = g_watch[p.vside];                           // (the log only)
        std::lock_guard<std::mutex> lk(w.m);
        if (w.victim.load() != p.v || w.thrower.load() != p.t) continue;
        ++w.vp_frames;
        if (p.flying) ++w.vp_flight;
        w.vp_pushed += -static_cast<int64_t>(pushed) * p.dir;
        w.vp_max = std::max<int64_t>(w.vp_max, p.now);
    }
}

// The hook, once (install_hooks): any type, field or method missing: Throw Distance off, said once
uint32_t field_path(TD* td, std::initializer_list<const char*> names, std::string& why, TD** last = nullptr) {
    uint32_t off = 0;
    bool first = true;
    for (const char* n : names) {
        API::Field* f = rfld(td, n, why);
        if (!f) return 0;
        off += first ? f->get_offset_from_base() : f->get_offset_from_fieldptr();
        first = false;
        td = f->get_type();
    }
    if (last) *last = td;
    return off;
}
uint32_t sfix_v(TD* td, std::string& why) {               // via.sfix's own value: its field "v", or the struct itself (4 bytes)
    if (!td) { if (why.empty()) why = "via.sfix not found"; return 0; }
    if (API::Field* v = field_of(td, "v")) return v->get_offset_from_fieldptr();
    if (td->get_valuetype_size() != 4 && why.empty()) why = td_name(td) + " is not a 4-byte via.sfix";
    return 0;
}
void install_distance() {
    std::string why;
    if (!types()) why = g_bad.empty() ? "the battle's types" : g_bad;
    TD* t = nullptr;
    if (why.empty()) { DT.o_pos_x = field_path(T.cplayer, { "pos", "x" }, why, &t); DT.o_pos_x += sfix_v(t, why); }
    if (why.empty()) { DT.o_start_x = field_path(T.cplayer, { "start_pos", "x" }, why, &t); DT.o_start_x += sfix_v(t, why); }
    if (why.empty()) { DT.o_root_x = field_path(T.cplayer, { "act_root", "x" }, why, &t); DT.o_root_x += sfix_v(t, why); }
    if (why.empty()) { DT.o_dest_x = field_path(T.cplayer, { "damage_info", "dest", "x" }, why, &t); DT.dest_size = int_size(t); }
    if (why.empty()) { DT.o_time = field_path(T.cplayer, { "damage_info", "time" }, why, &t); DT.time_size = int_size(t); }
    if (why.empty() && (DT.dest_size != 2 || !DT.time_size)) why = "cPlayer.damage_info.dest.x / time not a Short / an integer";
    if (why.empty()) { API::Field* rl = rfld(T.cplayer, "rl_dir", why, "System.Boolean"); if (rl) DT.o_rl = rl->get_offset_from_base(); }
    if (why.empty()) {
        DT.range_ck = method_of(T.cplayer, "pl_range_ck_imm", 0);
        if (!DT.range_ck) why = "nBattle.cPlayer.pl_range_ck_imm missing";
        else if (!method_of(T.cplayer, "setDamageInfo", 1)) why = "nBattle.cPlayer.setDamageInfo missing";
    }
    if (!why.empty()) { logf("throw kd: Throw Distance off: %s", why.c_str()); return; }
    DT.ok = true;
    int hooked = hook_all(T.cplayer, "setDamageInfo", pre_ds, post_ds);
    auto* tdb = api().tdb();
    {   // the flight's side: the thrower's speed (Attr1 0x1000) and the release row's Attr1 (both optional: the positions)
        std::string sw;
        TD* sx = nullptr;
        const uint32_t speed_x = field_path(T.cplayer, { "speed", "x" }, sw, &sx);
        const uint32_t speed_v = sw.empty() ? sfix_v(sx, sw) : 0;
        if (sw.empty()) DT.o_speed_x = speed_x + speed_v;
        std::string aw;
        if (API::Field* a1 = rfld(T.hit_dt, "Attr1", aw, "int")) { DT.o_attr1 = a1->get_offset_from_base(); DT.attr1_size = int_size(a1->get_type()); }
    }
    std::string ww;                                       // the stage wall (optional: without it a flight carries the whole X)
    {
        API::Field* cam = rfld(T.cplayer, "mpCamera", ww);
        TD* ct = tdb->find_type("nBattle.cCameraWork");
        if (!ct && cam) ct = cam->get_type();
        API::Field* l = ww.empty() ? rfld(ct, "scr_limit_l", ww, "System.Int32") : nullptr;
        API::Field* r = ww.empty() ? rfld(ct, "scr_limit_r", ww, "System.Int32") : nullptr;
        if (ww.empty() && cam && l && r) {
            DT.o_cam = cam->get_offset_from_base();
            DT.o_lim_l = l->get_offset_from_base();
            DT.o_lim_r = r->get_offset_from_base();
            DT.wall_ok = true;
        }
        if (TD* c = tdb->find_type("nBattle.Consts"))
            if (API::Field* b = c->find_field("PL_BODY_RANGE"); b && b->is_static()) DT.f_body = b;
    }
    std::string cw;                                       // the check (the log only)
    {
        API::Field* dty = rfld(T.cplayer, "damage_type", cw, "int");
        API::Field* r2 = cw.empty() ? rfld(T.cplayer, "routine_2", cw, "int") : nullptr;
        if (cw.empty() && !method_of(T.cplayer, "pl_range_ck_body", 1)) cw = "nBattle.cPlayer.pl_range_ck_body missing";
        if (cw.empty()) {
            DT.o_dmg_type = dty->get_offset_from_base();
            DT.dmg_type_size = int_size(dty->get_type());
            if (TD* e = dty->get_type(); e && e->is_enum())   // NAGE_BUTT: the enum's own constant, else 21 (the engine port's)
                if (API::Field* g = e->find_field("NAGE_BUTT"); g && g->is_static())
                    if (const void* d = g->get_init_data())
                        DT.nage_butt = DT.dmg_type_size == 1 ? *static_cast<const uint8_t*>(d) : DT.dmg_type_size == 2 ? *static_cast<const int16_t*>(d)
                                                                                                        : *static_cast<const int32_t*>(d);
            DT.o_r2 = r2->get_offset_from_base();
            DT.r2_size = int_size(r2->get_type());
            std::string tw;
            if (API::Field* st = rfld(T.cplayer, "scr_hosei_time", tw, "int")) { DT.o_scr_time = st->get_offset_from_base(); DT.has_scr_time = true; }
            DT.check_ok = true;
            hooked += hook_all(T.cplayer, "pl_range_ck_body", pre_rg, post_rg);
        }
    }
    std::string sl;                                       // the thrower's slide (optional: without it the give moves it at the release)
    {
        if (!DT.check_ok) sl = "the flight's state not readable (" + cw + ")";
        if (sl.empty() && !DT.o_speed_x) sl = "cPlayer.speed.x not found";
        API::Field* dmg = sl.empty() ? rfld(T.cplayer, "pDmgHitDT", sl) : nullptr;
        TD* hx = nullptr;
        TD* hy = nullptr;
        const uint32_t dx = sl.empty() ? field_path(T.hit_dt, { "MoveDest", "x" }, sl, &hx) : 0;
        const uint32_t dy = sl.empty() ? field_path(T.hit_dt, { "MoveDest", "y" }, sl, &hy) : 0;
        if (sl.empty() && (int_size(hx) != 2 || int_size(hy) != 2)) sl = "HIT_DT.MoveDest.x / .y not Shorts";
        if (sl.empty() && (!T.f_mt || !int_size(T.f_mt->get_type()))) sl = "HIT_DT.MoveTime not an integer";
        if (sl.empty() && !method_of(T.cplayer, "MoveAfter", 0)) sl = "nBattle.cPlayer.MoveAfter missing";
        if (sl.empty()) {
            DT.o_dmg_dt = dmg->get_offset_from_base();
            DT.o_hit_dx = dx;
            DT.o_hit_dy = dy;
            DT.o_hit_mt = T.f_mt->get_offset_from_base();
            DT.mt_size = int_size(T.f_mt->get_type());
            const int n = hook_all(T.cplayer, "MoveAfter", pre_ma, post_ma);
            hooked += n;
            if (n > 0) DT.slide_ok = true;
            else sl = "nBattle.cPlayer.MoveAfter not hooked";
        }
    }
    std::string pw;                                       // the body push of the rest of the throw (optional: without it the thrower's own
    {                                                     // walk into a cornered victim is not taken back)
        if (!DT.slide_ok) pw = "the slide is off";
        TD* ot = nullptr;
        uint32_t old_x = pw.empty() ? field_path(T.cplayer, { "pos_old", "x" }, pw, &ot) : 0;
        if (pw.empty()) old_x += sfix_v(ot, pw);
        API::Field* r1 = pw.empty() ? rfld(T.cplayer, "routine_1", pw, "int") : nullptr;
        API::Field* a0 = pw.empty() ? rfld(T.hit_dt, "Attr0", pw, "int") : nullptr;
        TD* sp = tdb->find_type("nBattle.sPlayer");
        if (pw.empty() && (!sp || !method_of(sp, "pl_body_range", 0))) pw = "nBattle.sPlayer.pl_body_range missing";
        if (pw.empty()) {
            DT.o_old_x = old_x;
            DT.o_r1 = r1->get_offset_from_base();
            DT.r1_size = int_size(r1->get_type());
            DT.o_attr0 = a0->get_offset_from_base();
            DT.attr0_size = int_size(a0->get_type());
            const int n = hook_all(sp, "pl_body_range", pre_br, post_br);
            hooked += n;
            if (n > 0) DT.push_ok = true;
            else pw = "nBattle.sPlayer.pl_body_range not hooked";
        }
    }
    logf("throw kd: Throw Distance ready (pos.x +0x%X, start_pos.x +0x%X, act_root.x +0x%X, damage_info.dest.x +0x%X, .time +0x%X, rl_dir "
         "+0x%X; %d hook(s): setDamageInfo%s%s%s); a flight's side: %s; the stage wall: %s; the flight check: %s; the thrower's slide: %s; "
         "the rest of the throw's body push: %s",
         DT.o_pos_x, DT.o_start_x, DT.o_root_x, DT.o_dest_x, DT.o_time, DT.o_rl, hooked, DT.check_ok ? ", pl_range_ck_body (the check only)" : "",
         DT.slide_ok ? ", MoveAfter (the slide)" : "", DT.push_ok ? ", sPlayer.pl_body_range (the push)" : "",
         DT.attr1_size ? strf("HIT_DT.Attr1 +0x%X, the thrower's facing / speed.x +0x%X", DT.o_attr1, DT.o_speed_x).c_str()
                       : "the positions (HIT_DT.Attr1 not found)",
         DT.wall_ok ? strf("mpCamera +0x%X, cCameraWork.scr_limit_l +0x%X / _r +0x%X, %s", DT.o_cam, DT.o_lim_l, DT.o_lim_r,
                           DT.f_body ? "nBattle.Consts.PL_BODY_RANGE" : "35 cm (nBattle.Consts.PL_BODY_RANGE not found)").c_str()
                    : strf("not known (%s): in the corner a flight's X is lost", ww.c_str()).c_str(),
         DT.check_ok ? strf("damage_type +0x%X NAGE_BUTT %d, routine_2 +0x%X, scr_hosei_time %s", DT.o_dmg_type, DT.nage_butt, DT.o_r2,
                            DT.has_scr_time ? strf("+0x%X", DT.o_scr_time).c_str() : "not found").c_str()
                     : strf("off (%s)", cw.c_str()).c_str(),
         DT.slide_ok ? strf("pDmgHitDT +0x%X, HIT_DT.MoveDest.x +0x%X / .y +0x%X, MoveTime +0x%X, after each MoveAfter", DT.o_dmg_dt, DT.o_hit_dx,
                            DT.o_hit_dy, DT.o_hit_mt).c_str()
                     : strf("off (%s): the thrower moves at the release", sl.c_str()).c_str(),
         DT.push_ok ? strf("pos_old.x +0x%X, routine_1 +0x%X, HIT_DT.Attr0 +0x%X: the thrower seen without our move until its throw ends",
                           DT.o_old_x, DT.o_r1, DT.o_attr0).c_str()
                    : strf("off (%s): the thrower's own walk into a cornered victim is not taken back", pw.c_str()).c_str());
}

// The distance in force for this battle and its log (once when on; the pushes counted per fighter, told when it ends)
struct DsBattle { int x = 0; uintptr_t d0 = 0, d1 = 0; std::string src; } g_dsb;
void ds_summary(const char* why) {
    uint32_t c[3][kDsKinds] = {};
    uint32_t total = 0;
    for (int sd = 0; sd < 3; ++sd)
        for (int k = 0; k < kDsKinds; ++k) { c[sd][k] = g_ds_count[sd][k].exchange(0); total += c[sd][k]; }
    if (g_dsb.x <= 0 && !total) return;
    auto side = [&](int sd) { return strf("%u (flights %u, moves %u, at the wall %u)", c[sd][0] + c[sd][1] + c[sd][2], c[sd][kDsFlight], c[sd][kDsMove], c[sd][kDsWall]); };
    logf("throw kd: Throw Distance +%d cm (%s) %s: P1 thrown %s time(s), P2 %s, others %u", g_dsb.x, g_dsb.src.c_str(), why, side(0).c_str(),
         side(1).c_str(), c[2][0] + c[2][1] + c[2][2]);
}
void ds_update(int x, const char* src, const Battle& b) {
    if (!DT.ok) { g_dist.store(0); return; }
    const bool known = b.dict[0] || b.dict[1];
    const bool other = known && (b.dict[0] != g_dsb.d0 || b.dict[1] != g_dsb.d1);
    if (other || x != g_dsb.x) {
        ds_summary(x != g_dsb.x && !other ? (x ? "changed" : "ended") : "ended (another battle)");
        if (known) { g_dsb.d0 = b.dict[0]; g_dsb.d1 = b.dict[1]; }
        if (other) g_watch_told.store(0);
        g_dsb.x = x;
        g_dsb.src = src;
        if (x > 0) logf("throw kd: Throw Distance +%d cm in force (%s), game mode %d", x, src, b.mode);
    }
    g_dist.store(x);
}

// The protection in force for this battle (the frame's gates) and its log: once per battle when it is on, the writes counted per
// fighter told when it ends (the battle over, another battle, another value)
struct TpBattle { int p = 0; uintptr_t d0 = 0, d1 = 0; std::string src; } g_tpb;
void tp_summary(const char* why) {
    uint32_t w[3] = {};
    for (int s = 0; s < 3; ++s) w[s] = g_tp_wakeups[s].exchange(0);
    if (g_tpb.p <= 0 && !(w[0] + w[1] + w[2])) return;
    logf("throw kd: Throw Protection %d F (%s) %s: P1 %u wake-up(s), P2 %u, other fighters %u (other transitions left alone)", g_tpb.p,
         g_tpb.src.c_str(), why, w[0], w[1], w[2]);
}
void tp_update(int p, const char* src, const Battle& b) {
    if (!PT.ok) { g_tp.store(0); return; }
    g_tp_pl[0].store(b.pl[0]);
    g_tp_pl[1].store(b.pl[1]);
    const bool known = b.dict[0] || b.dict[1];      // (a battle being loaded: its fighters' data not there yet)
    const bool other = known && (b.dict[0] != g_tpb.d0 || b.dict[1] != g_tpb.d1);
    if (other || p != g_tpb.p) {
        tp_summary(p != g_tpb.p && !other ? (p ? "changed" : "ended") : "ended (another battle)");
        if (known) { g_tpb.d0 = b.dict[0]; g_tpb.d1 = b.dict[1]; }
        g_tpb.p = p;
        g_tpb.src = src;
        if (p > 0) logf("throw kd: Throw Protection %d F in force (%s), game mode %d", p, src, b.mode);
    }
    g_tp.store(p);
}

// ---- the battle (game thread, frame) ----
// A live Custom Room battle's Test Room N, P (`p`), X (`d`) and raw Drive Rush bit (`r`), -1 each when not one; told once per
// battle in the log
int room_battle(int mode, bool online, int& p, int& d, int& r) {
    p = d = r = -1;
    if (!room_on()) return -1;
    Obj* m = room_manager();
    if (!is_a(m, R.manager)) return -1;
    const Ref est = sub(ref_of(m), R.m_est);
    if (!est.p) { g_est_said = 0; return -1; }
    if (mode <= 0) return -1;                        // the battle's mode not set yet (seen 15/12: mode 0 one frame before 17): decided then
    uint16_t type = 0;
    uint32_t booth = 0, bits = 0;
    read_at(est, R.est_type, type);
    read_at(sub(sub(est, R.est_booth), R.be_info), R.bi_id, booth);
    read_at(sub(ref_of(m), R.m_room), R.ri_bits, bits);
    const int n = room_battle_frames(mode, online, type, booth, bits);
    if (n >= 0) { p = marker_protection(bits); d = marker_distance(bits); r = marker_raw_dr(bits); }
    const uintptr_t at = reinterpret_cast<uintptr_t>(est.p);
    if (at != g_est_said) {
        g_est_said = at;
        const bool marked = room_marked(bits, booth);
        const std::string verdict = n > 0 || p > 0 || d > 0 || r > 0 ? strf("Test Room, -%d F, %s, %s, %s (the room's values)", n, prot_text(p).c_str(),
                                                                            dist_text(d).c_str(), rdr_text(r).c_str())
                                  : n == 0 ? std::string("Test Room, 0 F, the game's protection, distance and raw Drive Rush: nothing to change")
                                  : !marked ? std::string("not a Test Room")
                                  : mode != kModeCustomRoom ? std::string("booth marked as a Test Room, but the game mode is not CUSTOM_ROOM (17): left as the game has it")
                                  : std::string("booth marked as a Test Room, but not a One on One cabinet: left as the game has it");
        logf("throw kd: Custom Room battle: game mode %d, booth %u, cabinet type %u, room bits 0x%08X: %s", mode, booth, type, bits, verdict.c_str());
    }
    return n;
}

// A room's training area (mode 2, offline: a Training cabinet, or "Go to Solo Training" while seated at any cabinet): the room's N
// when the cabinet sat at is marked (training_room_frames; 0..30, 0 = nothing to change), 0 / 0 / 0 at any other cabinet of the
// room (room_training_values: the player's rows never apply inside a room), -1 outside a room (the player's row decides).
// Decided again when the battle's fighters change and every 60 frames; told once per battle, and again when it changes. The
// room's session flag (NetworkServerManager.IsEnableCustomRoomSession) is only told, to check in game that RoomInfo is gone
// once the room is left.
struct TrainingArea { uintptr_t d0 = 0, d1 = 0; uint32_t next = 0; int n = -1, p = -1, x = -1, r = -1; bool said = false; } g_ta;
int training_room(const Battle& b, int& p, int& x, int& r) {
    p = x = r = -1;
    if (!room_on()) return -1;
    const bool same = b.dict[0] == g_ta.d0 && b.dict[1] == g_ta.d1;
    if (same && g_frame < g_ta.next) { p = g_ta.p; x = g_ta.x; r = g_ta.r; return g_ta.n; }
    if (!same) { g_ta.d0 = b.dict[0]; g_ta.d1 = b.dict[1]; g_ta.said = false; }
    g_ta.next = g_frame + 60;
    const int was = g_ta.n, was_p = g_ta.p, was_x = g_ta.x, was_r = g_ta.r;
    g_ta.n = g_ta.p = g_ta.x = g_ta.r = -1;
    Obj* m = room_manager();
    const Ref ri = is_a(m, R.manager) ? sub(ref_of(m), R.m_room) : Ref{};
    if (!ri.p) return -1;                            // not inside a room: the player's own Training
    uint32_t bits = 0;
    read_at(ri, R.ri_bits, bits);
    int sit_type = -1;
    uint32_t sit_booth = 0;
    const char* sit_from = "not read";
    for (int i = 0; i < 2; ++i) {
        Obj* bi = R.sit[i] ? call_obj(R.sit[i], m) : nullptr;
        if (!is_a(bi, R.booth_info)) continue;
        uint16_t t = 0;
        uint32_t id = 0;
        if (!read_at(ref_of(bi), R.bb_type, t) || !read_at(sub(ref_of(bi), R.bb_info), R.bb_id, id)) continue;
        sit_type = t;
        sit_booth = id;
        sit_from = i == 0 ? "GetSitBoothInfo" : "GetJoinBoothInfo";
        break;
    }
    const bool marked = training_room_frames(bits, sit_type, sit_booth) >= 0;
    const RoomValues rv = room_training_values(true, bits, sit_type, sit_booth);
    g_ta.n = rv.n;
    g_ta.p = rv.p;
    g_ta.x = rv.x;
    g_ta.r = rv.r;
    p = g_ta.p;
    x = g_ta.x;
    r = g_ta.r;
    if (!g_ta.said || g_ta.n != was || g_ta.p != was_p || g_ta.x != was_x || g_ta.r != was_r) {
        g_ta.said = true;
        // NetworkServerManager is no singleton of its own: app.network.NetworkManager.get_Server() (else the static Network.get_Server)
        Obj* ns = nullptr;
        if (Obj* nm = api().get_managed_singleton("app.network.NetworkManager")) ns = call_obj(nm, "get_Server");
        if (!ns)
            if (TD* net = api().tdb()->find_type("app.network.Network")) ns = call_obj(method_of(net, "get_Server", 0), nullptr);
        bool ns_ok = false;
        const bool session = ns ? call_bool(ns, "get_IsEnableCustomRoomSession", {}, &ns_ok) : false;
        const char* kind = sit_type == kCabinetTraining ? "Training Test Room" : sit_type == kCabinetVersus ? "Test Room's solo training" : "a marked room";
        logf("throw kd: Custom Room training area (game mode %d, the room's session %s): room bits 0x%08X (marked slot(s) %s), seat booth %u, "
             "cabinet type %d (%s): %s", b.mode, !ns || !ns_ok ? "not read" : session ? "on" : "OFF", bits, slot_letters(marked_slots(bits)).c_str(),
             sit_booth, sit_type, sit_from,
             !marked ? "not a marked cabinet: 0 F, the game's protection, distance and raw Drive Rush (the player's rows never apply inside a room)"
             : g_ta.n > 0 || g_ta.p > 0 || g_ta.x > 0 || g_ta.r > 0
                 ? strf("%s, -%d F, %s, %s, %s (the room's values)", kind, g_ta.n, prot_text(g_ta.p).c_str(), dist_text(g_ta.x).c_str(),
                        rdr_text(g_ta.r).c_str()).c_str()
                 : strf("%s, 0 F, the game's protection, distance and raw Drive Rush: nothing to change", kind).c_str());
    }
    return g_ta.n;
}

// throw_kd_matches.json read again when it changed (under g_matches_mx): { "<replay key>": { "kd": N, "tp": P }, ... }, the newest
// last (a plain number: N, from the build before Throw Protection)
uint64_t matches_stamp() {
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (!GetFileAttributesExA(kMatches, GetFileExInfoStandard, &fa)) return 0;
    return ((uint64_t(fa.ftLastWriteTime.dwHighDateTime) << 32) | fa.ftLastWriteTime.dwLowDateTime) ^ fa.nFileSizeLow;
}
void read_matches() {
    const uint64_t st = matches_stamp();
    if (st == g_matches_stamp) return;
    g_matches_stamp = st;
    g_matches.clear();
    if (!st) return;
    std::string text = read_file(kMatches);
    if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) text.erase(0, 3);
    Json j;
    if (!json_parse(text, j) || j.kind != Json::Object) { logf("throw kd: throw_kd_matches.json is not a JSON object: no replay patched"); return; }
    for (const auto& [k, v] : j.obj) {
        if (v.kind == Json::Number) { g_matches.emplace_back(k, MatchValues{ static_cast<int>(v.as_int()), 0 }); continue; }
        if (v.kind != Json::Object) continue;
        MatchValues mv;
        if (const Json* kd = v.get("kd"); kd && kd->kind == Json::Number) mv.kd = static_cast<int>(kd->as_int());
        if (const Json* tp = v.get("tp"); tp && tp->kind == Json::Number) mv.tp = static_cast<int>(tp->as_int());
        if (const Json* ds = v.get("dist"); ds && ds->kind == Json::Number) mv.dist = static_cast<int>(ds->as_int());
        if (const Json* rr = v.get("rdr"); rr && rr->kind == Json::Number) mv.rdr = static_cast<int>(rr->as_int());
        if (const Json* hj = v.get("hs"); hj && hj->kind == Json::Number) mv.hs = hj->as_int() == 0 ? 0 : 1;
        g_matches.emplace_back(k, mv);
    }
    logf("throw kd: throw_kd_matches.json read, %zu Test Room match(es)", g_matches.size());
}
bool write_matches() {
    Json j;
    j.kind = Json::Object;
    for (const auto& [k, mv] : g_matches) {
        Json v, kd, tp, ds, rr, hj;
        v.kind = Json::Object;
        kd.kind = tp.kind = ds.kind = rr.kind = hj.kind = Json::Number;
        kd.num = mv.kd;
        tp.num = mv.tp;
        ds.num = mv.dist;
        rr.num = mv.rdr;
        hj.num = mv.hs;
        v.obj.emplace_back("kd", kd);
        v.obj.emplace_back("tp", tp);
        v.obj.emplace_back("dist", ds);
        v.obj.emplace_back("rdr", rr);
        v.obj.emplace_back("hs", hj);
        j.obj.emplace_back(k, v);
    }
    CreateDirectoryA("reframework/data/SF6_CostumeSlots_data", nullptr);
    const bool ok = write_file(kMatches, json_write(j) + "\n");
    g_matches_stamp = matches_stamp();
    return ok;
}

bool online_now() {
    if (!types()) { go_off(g_bad); return false; }
    const uintptr_t set = static_slot(T.gb_setting, T.slot_setting);
    return set && rd<uint8_t>(set + T.o_online) != 0;
}
int mode_now() {
    if (!types()) return -1;
    const uintptr_t cfg = static_slot(T.gb_config, T.slot_config);
    return cfg ? rd<int32_t>(cfg + T.o_mode) : -1;
}

const char* why_not(int n, const Battle& b, int room_n, int training_n, const char* held = nullptr) {
    if (!b.present) return "no battle";
    if (b.mode == kModeReplay) return "a replay of a match not played in a Test Room";
    if (b.online) return held ? held : room_n == 0 ? "a Test Room whose N is 0" : "an online battle that is not a Test Room";
    if (training_n == 0) return "a room's training area: an unmarked cabinet, or a Test Room whose N is 0";
    if (n <= 0) return "the row is Off";
    return "not an offline Training or Versus battle";
}

void step(int row) {
    if (!types()) { go_off(g_bad); return; }
    const Battle b = read_battle();
    if (!g_bad.empty()) { go_off(g_bad); return; }
    int room_p = -1, training_p = -1, room_x = -1, training_x = -1, room_r = -1, training_r = -1;
    int room_n = b.present && b.online && b.mode != kModeReplay ? room_battle(b.mode, b.online, room_p, room_x, room_r) : -1;
    const int training_n = b.present && !b.online && b.mode == kModeTraining ? training_room(b, training_p, training_x, training_r) : -1;
    const bool replay = b.present && b.mode == kModeReplay;
    const int replay_n = replay ? g_replay_n.load() : 0;
    const int replay_p = replay ? g_replay_p.load() : -1;
    const int replay_x = replay ? g_replay_d.load() : -1;
    const int replay_r = replay ? g_replay_r.load() : -1;
    g_fighter[0].store(b.pl[0]);
    g_fighter[1].store(b.pl[1]);
    // The input handshake (handshake.cpp, Wael's GO 15/12): a live Test Room's values apply only once both players' mods said so
    // through the match's inputs on round 1's READY; until then, and for the whole match when not, nothing of the room applies
    hs::Frame hf;
    hf.test = b.present && !b.online && (b.mode == kModeVersus2P || b.mode == kModeVersusCpu) && costumes::hs_offline_test();
    hf.battle = (b.present && b.online && b.mode == kModeCustomRoom) || hf.test;
    hf.pl0 = b.pl[0];
    hf.pl1 = b.pl[1];
    hf.room = room_n >= 0 && b.online;
    hf.n = room_n;
    hf.p = room_p;
    hf.x = room_x;
    hf.r = room_r;
    const hs::Out hv = hs::update(hf);
    if (hf.room) {                                   // a live Test Room battle: its values and the handshake's result kept for its replay
        g_live_room_n.store(room_n);
        g_live_room_p.store(room_p);
        g_live_room_d.store(room_x);
        g_live_room_r.store(room_r);
        if (hv.held) g_live_room_hs.store(hv.result);   // (-1 while it waits, then its decision: kept once the gate is idle, for the replay)
        g_live_room_frame.store(g_frame);
    }
    if (twopc::on()) {                               // the 2-PC diagnostics (settings.json "two_pc_diag"): read only
        twopc::Battle tb;
        tb.present = b.present;
        tb.online = b.online;
        tb.custom_room = b.mode == kModeCustomRoom;
        tb.live_room = room_n >= 0 && b.online;
        tb.mode = b.mode;
        tb.pl[0] = b.pl[0];
        tb.pl[1] = b.pl[1];
        tb.n = room_n;
        tb.p = room_p;
        tb.x = room_x;
        tb.r = room_r;
        tb.bits_ok = tb.live_room && room_bits(tb.bits);
        twopc::battle(tb);
    }
    const char* held = hv.held && !hv.apply ? hv.why : nullptr;
    if (hv.held) {                                   // the room's values as the handshake lets them (frozen at its decision)
        room_n = hv.apply ? hv.n : -1;
        room_p = hv.apply ? hv.p : -1;
        room_x = hv.apply ? hv.x : -1;
        room_r = hv.apply ? hv.r : -1;
    }
    const int n = frames_wanted(row, b.present, b.mode, b.online, room_n, training_n, replay_n);
    // Throw Protection: the same gates, its own values
    const int prot = sanitize_prot(g_prot.load(std::memory_order_relaxed));
    const int tp = protection_wanted(prot, b.present, b.mode, b.online, room_p, training_p, replay_p);
    tp_update(tp, replay ? "a Test Room match's replay" : b.online ? "the room's value" : training_p >= 0 ? "the room's value, its training area"
                                                                                                    : "the Throw Protection row", b);
    // Throw Distance: the same gates, its own values (it needs the release rows: collected below even with the knockdown Off)
    const int xrow = sanitize_dist(g_dist_row.load(std::memory_order_relaxed));
    const int dist = protection_wanted(xrow, b.present, b.mode, b.online, room_x, training_x, replay_x);
    if (DT.check_ok) watch_frame(b);                  // (the log only: an extended flight told once it has landed)
    ds_update(dist, replay ? "a Test Room match's replay" : b.online ? "the room's value" : training_x >= 0 ? "the room's value, its training area"
                                                                                                        : "the Throw Distance row", b);
    // Parry Drive Rush Specials (raw_dr.cpp): the same gates, its own values (a Test Room battle, a marked cabinet's training area and a
    // Test Room match's replay: the room's bit; anywhere else in a room: the game's own, never the row: rule 1)
    const int rrow = rawdr::row();
    const int rdr = protection_wanted(rrow, b.present, b.mode, b.online, room_r, training_r, replay_r);
    rawdr::update(rdr, rdr ? (replay ? "a Test Room match's replay" : b.online ? "the room's value" : training_r >= 0 ? "the room's value, its training area"
                                                                                                                    : "the Parry Drive Rush Specials row")
                           : !b.present ? "no battle" : replay ? "a replay, not of a Test Room match with it"
                           : b.online ? (held ? held : "an online battle, not a Test Room with it")
                           : training_r >= 0 ? "a room's training area without it" : rrow <= 0 ? "the row is Game" : "not an offline Training or Versus battle",
                  b.pl[0], b.pl[1], b.present && b.online && (!hv.held || hv.apply));
    if (!n && !dist) {
        if (active()) put_back_all(strf("%s, game mode %d", why_not(row, b, room_n, training_n, held), b.mode).c_str());   // (nothing patched: quietly)
        return;
    }
    if (n != g_n) {
        if (active()) put_back_all(strf("the frames changed to %d F%s", -n, room_n > 0 ? " (a Test Room)" : training_n > 0 ? " (a room's marked cabinet)" :
                                                                          replay_n ? " (a Test Room match's replay)" : "").c_str());
        g_n = n;
    }
    for (int i = 0; i < 2; ++i) {
        Side& s = g_side[i];
        if (b.dict[i] != s.dict) {
            if (s.dict) put_back_side(i, " has new hit data (a new battle or fighter)");
            s = Side{};
            s.dict = b.dict[i];
            clear_release_rows(i);
        }
        if (!s.dict || s.done || g_frame < s.next) continue;
        patch_side(i, b.pl[i], n, b.mode);
        if (!g_bad.empty()) { go_off(g_bad); return; }
    }
    verify();
    if (!g_bad.empty()) go_off(g_bad);
}

} // namespace

// ---- shared with raw_dr.cpp (game thread): the same reads as the throws', nothing of this file's state left changed ----
std::vector<Obj*> bank_actions(Obj* player, uint32_t action, std::string& why) {
    std::vector<Obj*> out;
    if (g_off || !types()) { why = g_bad.empty() ? std::string("the battle's types are not as measured") : g_bad; return out; }
    const std::string was = g_bad;
    g_bad.clear();
    [&] {
        Obj* eng = action_engine(player);
        if (!eng) { why = "no mpActParam.ActionPart._Engine"; return; }
        Obj* res = obj_at(eng, field_at(eng->get_type_definition(), "mResource", kOffResource));
        const int32_t banks = arr_length(res);
        Obj* fab = banks > kBank ? arr_value(res, kBank) : nullptr;
        if (!fab) { why = strf("no character bank (mResource: %d)", banks); return; }
        Obj* sd = obj_at(fab, field_at(fab->get_type_definition(), "StyleDict", kOffStyleDict));
        for (Obj* style : dict_values(sd)) {
            if (!g_bad.empty()) return;
            Obj* al = obj_at(style, field_at(style->get_type_definition(), "ActionList", kOffActionList));
            Obj* act = g_bad.empty() ? dict_get(al, action) : nullptr;
            if (act && std::find(out.begin(), out.end(), act) == out.end()) out.push_back(act);
        }
    }();
    if (!g_bad.empty()) { why = g_bad; out.clear(); }
    g_bad = was;
    return out;
}
Obj* action_engine(Obj* player) {
    if (!alive(player) || !types()) return nullptr;
    const Ref part = sub(sub(ref_of(player), T.f_actparam), "ActionPart");
    return sub(part, "_Engine").obj();
}
std::string fighter_name(Obj* player) {
    if (!alive(player) || !types()) return "a fighter not read";
    return fighter_of(fighter_id(player));
}
int int_size_of(TD* td) { return int_size(td); }

void set_frames(int n) {
    n = sanitize(n);
    const int was = g_frames.exchange(n);
    if (was == n || (was < 0 && n == 0)) return;     // (Off at start: nothing to say)
    if (n) logf("throw kd: Throw Knockdown -%d F%s", n, g_off ? " (off until the game restarts: see above)" : "");
    else logf("throw kd: Throw Knockdown Off");
}

// Replay Outfits' journal (replay_outfits.cpp, CreateSaveData): an online match just ended, its replay's key. A live Test Room
// battle patched within the last 10 s: the key kept with its N in throw_kd_matches.json, for its replay.
void match_ended(const std::string& key, int mode) {
    const MatchValues v{ g_live_room_n.load(), g_live_room_p.load(), g_live_room_d.load(), g_live_room_r.load() > 0 ? 1 : 0,
                         g_live_room_hs.load() == 1 ? 1 : 0 };
    if (key.empty() || mode != kModeCustomRoom || !v.any() || g_frame - g_live_room_frame.load() > kLiveRoomAge) return;
    bool ok = false;
    {
        std::lock_guard lk(g_matches_mx);
        read_matches();
        remember_match(g_matches, key, v);
        ok = write_matches();
    }
    logf("throw kd: Test Room match %s kept for its replay (-%d F, %s, %s, %s; %s)%s", key.c_str(), v.kd, prot_text(v.tp).c_str(),
         dist_text(v.dist).c_str(), rdr_text(v.rdr).c_str(), v.hs ? "the handshake applied them" : "the handshake applied NOTHING: its replay stays the game's own",
         ok ? "" : ": throw_kd_matches.json NOT written");
}

// A replay's description set up (replay_outfits.cpp, setupDesc): its key ("" first, at every setup: no replay known). A key in
// throw_kd_matches.json: the replay is patched with its N.
void replay_started(const std::string& key) {
    MatchValues v;
    if (!key.empty()) {
        std::lock_guard lk(g_matches_mx);
        read_matches();
        v = match_values(g_matches, key);
    }
    const bool on = v.applied();                     // (a match where the input handshake applied nothing: the game's own)
    g_replay_n.store(on ? v.kd : 0);
    g_replay_p.store(on ? v.tp : 0);
    g_replay_d.store(on ? v.dist : 0);
    g_replay_r.store(on ? v.rdr : 0);
    if (!key.empty())
        logf("throw kd: replay %s: %s", key.c_str(),
             on ? strf("a Test Room match, -%d F, %s, %s, %s", v.kd, prot_text(v.tp).c_str(), dist_text(v.dist).c_str(), rdr_text(v.rdr).c_str()).c_str()
             : v.any() ? "a Test Room match where the input handshake applied nothing (left as the game has it)"
                       : "not a Test Room match (left as the game has it)");
}

void set_prot(int p) {
    p = sanitize_prot(p);
    const int was = g_prot.exchange(p);
    if (was == p || was < 0) return;                 // (the value at start: told by frame())
    if (p) logf("throw kd: Throw Protection %d F", p);
    else logf("throw kd: Throw Protection Game (the game's own)");
}
void set_dist(int cm) {
    cm = sanitize_dist(cm);
    const int was = g_dist_row.exchange(cm);
    if (was == cm || was < 0) return;
    if (cm) logf("throw kd: Throw Distance +%d cm", cm);
    else logf("throw kd: Throw Distance Game (the game's own)");
}
void set_dist_online(int cm) {
    cm = sanitize_dist(cm);
    const int was = g_dist_online.exchange(cm);
    if (was == cm || was < 0) return;
    if (cm) logf("throw kd: Throw Distance Online +%d cm (the rooms this player creates from now on)", cm);
    else logf("throw kd: Throw Distance Online Game (the rooms this player creates from now on)");
}
void set_raw_dr_online(int r) {
    r = rawdr::sanitize(r);
    const int was = g_rdr_online.exchange(r);
    if (was == r || was < 0) return;
    logf("throw kd: Parry Drive Rush Specials Online %s (the rooms this player creates from now on)", r ? "Blocked" : "Game (the game's own)");
}
void set_prot_online(int p) {
    p = sanitize_prot(p);
    const int was = g_prot_online.exchange(p);
    if (was == p || was < 0) return;
    if (p) logf("throw kd: Throw Protection Online %d F (the rooms this player creates from now on)", p);
    else logf("throw kd: Throw Protection Online Game (the rooms this player creates from now on)");
}

void set_frames_online(int n) {
    n = sanitize(n);
    const int was = g_frames_online.exchange(n);
    if (was == n || was < 0) return;                 // (the value at start: told by frame())
    if (n) logf("throw kd: Throw Knockdown Online -%d F (the rooms this player creates from now on)", n);
    else logf("throw kd: Throw Knockdown Online Off (the rooms this player creates from now on: marked, nothing changed)");
}

// ---- The replay upload at a Test Room match's end (Wael's GO 16/12: the one write of this part in an online match) ----
// The game (read in the executable, 16/12): app.battle.OnlineMatchParma.Setup sets IsUploadUser at each online match's setup,
// true on exactly one of the two PCs; app.battle.bBattleFlow.startSendFightEnd reads it (OnlineMatch +0x68) and sends it as
// fight_end's is_replay_upload; startMatchingBattleResult then calls app.BattleUploadManager.Reqeust (its only caller: the
// replay and the Rival AI's training data go up) only while IsUploadUser is still true. The other PC takes that path with false.
// So: a Test Room match the input handshake applied (throw_kd_logic.hpp's upload_decision; since 16/12 the pattern says "this
// mod skips the upload", so both mods do), a pre-hook on startSendFightEnd writes IsUploadUser = false before the game reads it:
// fight_end asks for no replay and Reqeust is never called (the path of the player who does not upload). Any other online
// match: IsUploadUser read and told, never written (the 2-PC test's read-only probe: one line at every online match's end,
// also in the 2-PC sync log with settings.json "two_pc_diag").
// Safety net: a pre-hook on Reqeust skips the call while this match's skip is set (set by the decision; cleared by the next
// decision, the next OnlineMatchParma.Setup, or that one skip). Each field by name at the offset read in the executable
// (bBattleFlow.OnlineMatch +0x150, OnlineMatchParma.IsUploadUser +0x68; its ReplayUploadUrl / TrainingDataUploadUrl +0x70 /
// +0x78 when the type names them); one not as read: the part off, the game's upload untouched, said once. Each method hooked
// only after the R18 code check (no other method enters its code). Never logged: URLs, fight ids, accounts.
namespace {
constexpr const char* kUploadCache = "reframework/data/SF6_CostumeSlots_data/codecheck_upload.txt";
constexpr uint32_t kOffOnlineMatch = 0x150, kOffUploadUser = 0x68, kOffReplayUrl = 0x70, kOffTrainingUrl = 0x78;
struct Upload {
    TD* flow = nullptr;                 // app.battle.bBattleFlow
    TD* om = nullptr;                   // app.battle.OnlineMatchParma
    TD* mgr = nullptr;                  // app.BattleUploadManager
    bool started = false, done = false;
    bool req_args = false;              // Reqeust's arguments as read (String, String, String, Byte[]): the log reads them
} U;
codecheck::Batch g_up_check;
std::atomic<bool> g_up_on{false};       // startSendFightEnd hooked, the fields as read
std::atomic<bool> g_up_net{false};      // Reqeust and Setup hooked
std::atomic<bool> g_up_skip{false};     // this match's upload skipped (the safety net's flag)
std::atomic<int> g_up_foreign{0};

void up_off(const char* why) {
    g_up_on.store(false);
    g_up_net.store(false);
    g_up_skip.store(false);
    logf("throw kd: replay upload: OFF until the game restarts (%s): every match's upload stays the game's own", why);
}

void on_fight_end(Obj* flow) {
    g_up_skip.store(false);                           // (a new decision for this match)
    if (!is_a(flow, U.flow)) {
        if (g_up_foreign.fetch_add(1) == 0)
            logf("throw kd: replay upload: startSendFightEnd called on a %s, not a bBattleFlow: left alone (said once)", type_name(flow).c_str());
        return;
    }
    const uintptr_t om = rd<uintptr_t>(reinterpret_cast<uintptr_t>(flow) + kOffOnlineMatch);
    if (!om || !is_a(reinterpret_cast<Obj*>(om), U.om)) {
        logf("throw kd: replay upload: a match's end: bBattleFlow.OnlineMatch %s: nothing read, the game's upload untouched",
             om ? "is not an OnlineMatchParma" : "is null");
        return;
    }
    const int user = rd<uint8_t>(om + kOffUploadUser);
    const int mode = mode_now();
    const int n = g_live_room_n.load(), p = g_live_room_p.load(), d = g_live_room_d.load(), r = g_live_room_r.load() > 0 ? 1 : 0;
    const int hs = g_live_room_hs.load();
    const uint32_t age = g_frame - g_live_room_frame.load();
    const UploadDecision dec = upload_decision(mode, n, p, d, r, hs, age);
    const std::string room = age <= kLiveRoomAge ? strf(" (room read %u frame(s) ago: -%d F, %s, %s, %s; handshake %d)", age, n < 0 ? 0 : n,
                                                        prot_text(p).c_str(), dist_text(d).c_str(), rdr_text(r).c_str(), hs)
                                                 : std::string();
    if (!dec.skip) {
        logf("throw kd: replay upload: a match's end (mode %d, IsUploadUser %d read): KEPT, %s%s: nothing written", mode, user, dec.why, room.c_str());
        twopc::event(strf("UPLOAD mode=%d is_upload_user=%d decision=keep", mode, user));
        return;
    }
    if (user != 0 && user != 1) {                     // (a bool holds 0 or 1: anything else, the field is not what was read)
        logf("throw kd: replay upload: a match's end: IsUploadUser reads %d, not a bool: nothing written", user);
        return;
    }
    g_up_skip.store(true);
    if (user) *reinterpret_cast<uint8_t*>(om + kOffUploadUser) = 0;
    logf("throw kd: replay upload: a match's end (mode %d, IsUploadUser %d read): SKIPPED, %s%s: %s", mode, user, dec.why, room.c_str(),
         user ? "IsUploadUser 1 -> 0 (fight_end asks for no replay; Reqeust never called: the path of the player who does not upload)"
              : "IsUploadUser already 0, nothing written (the other PC uploads: its mod skips it too)");
    twopc::event(strf("UPLOAD mode=%d is_upload_user=%d decision=skip wrote=%d", mode, user, user));
}

int pre_fight_end(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (!g_up_on.load(std::memory_order_relaxed)) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    try { on_fight_end(argc >= 2 ? reinterpret_cast<Obj*>(argv[1]) : nullptr); } catch (...) { up_off("an exception at a match's end"); }
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
int pre_upload_req(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (!g_up_net.load(std::memory_order_relaxed)) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    try {
        Obj* self = argc >= 2 ? reinterpret_cast<Obj*>(argv[1]) : nullptr;
        if (!is_a(self, U.mgr)) {
            if (g_up_foreign.fetch_add(1) == 0)
                logf("throw kd: replay upload: Reqeust called on a %s, not the BattleUploadManager: left alone (said once)", type_name(self).c_str());
            return REFRAMEWORK_HOOK_CALL_ORIGINAL;
        }
        std::string what = "its arguments not read";
        if (U.req_args && argc >= 6) {                // (whether the server gave each URL, never what it is)
            Obj* rep = reinterpret_cast<Obj*>(argv[3]);
            Obj* trn = reinterpret_cast<Obj*>(argv[4]);
            const int32_t bytes = arr_length(reinterpret_cast<Obj*>(argv[5]));
            what = strf("replay URL %s, training data URL %s, %d replay byte(s)", alive(rep) && !str(rep).empty() ? "given" : "empty",
                        alive(trn) && !str(trn).empty() ? "given" : "empty", bytes);
        }
        if (g_up_skip.exchange(false)) {
            logf("throw kd: replay upload: BattleUploadManager.Reqeust called after a skipped match's end (%s): SKIPPED (the safety net; nothing "
                 "goes up)", what.c_str());
            twopc::event("UPLOAD reqeust=skipped");
            return REFRAMEWORK_HOOK_SKIP_ORIGINAL;
        }
        logf("throw kd: replay upload: BattleUploadManager.Reqeust called (%s): the game's upload", what.c_str());
        twopc::event("UPLOAD reqeust=called");
    } catch (...) {
        up_off("an exception in BattleUploadManager.Reqeust's hook");
    }
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
int pre_match_setup(int, void**, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (g_up_net.load(std::memory_order_relaxed) && g_up_skip.exchange(false))
        logf("throw kd: replay upload: a new online match set up: the last match's skip cleared (its Reqeust never came: the game took the "
             "path of the player who does not upload)");
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}

// The fields as read in the executable; "" when they are, else why not
std::string upload_fields() {
    std::string why;
    API::Field* f = rfld(U.flow, "OnlineMatch", why, "app.battle.OnlineMatchParma");
    if (f && (f->is_static() || f->get_offset_from_base() != kOffOnlineMatch))
        return strf("bBattleFlow.OnlineMatch at +0x%X, read at +0x%X in the executable", f->get_offset_from_base(), kOffOnlineMatch);
    API::Field* u = f ? rfld(U.om, "IsUploadUser", why, "System.Boolean") : nullptr;
    if (u && (u->is_static() || u->get_offset_from_base() != kOffUploadUser))
        return strf("OnlineMatchParma.IsUploadUser at +0x%X, read at +0x%X in the executable", u->get_offset_from_base(), kOffUploadUser);
    if (!f || !u) return why;
    const struct { const char* name; uint32_t at; } urls[] = { { "ReplayUploadUrl", kOffReplayUrl }, { "TrainingDataUploadUrl", kOffTrainingUrl } };
    for (const auto& e : urls) {                      // (named by the type: where the executable reads them too; not named: not needed)
        std::string none;
        API::Field* s = rfld(U.om, e.name, none, "System.String");
        if (s && s->get_offset_from_base() != e.at)
            return strf("OnlineMatchParma.%s at +0x%X, read at +0x%X in the executable", e.name, s->get_offset_from_base(), e.at);
    }
    return "";
}

void upload_start() {
    U.started = true;
    auto* tdb = api().tdb();
    U.flow = tdb->find_type("app.battle.bBattleFlow");
    U.om = tdb->find_type("app.battle.OnlineMatchParma");
    U.mgr = tdb->find_type("app.BattleUploadManager");
    auto own = [](TD* td, const char* name, int np) -> Method* {     // the type's own method, that many arguments, never static
        Method* m = td ? method_of(td, name, np) : nullptr;
        return m && m->get_declaring_type() == td && static_cast<int>(m->get_num_params()) == np && !m->is_static() ? m : nullptr;
    };
    g_up_check.add(own(U.flow, "startSendFightEnd", 0), "app.battle.bBattleFlow.startSendFightEnd()");
    g_up_check.add(own(U.mgr, "Reqeust", 4), "app.BattleUploadManager.Reqeust(String, String, String, Byte[])");
    g_up_check.add(own(U.om, "Setup", 1), "app.battle.OnlineMatchParma.Setup(1)");
    g_up_check.start(kUploadCache, "throw kd: replay upload");
}

void upload_install() {
    U.done = true;
    g_up_check.log_summary();
    if (g_up_check.failed()) { logf("throw kd: replay upload: OFF (the code check failed): every match's upload stays the game's own"); return; }
    for (size_t i = 0; i < g_up_check.size(); ++i) {
        const auto& e = g_up_check.entry(i);
        if (!g_up_check.method(i)) logf("hook %s: not found (game update?)", e.label.c_str());
        else if (!g_up_check.unique(i))
            logf("hook %s: REFUSED (R18): %d other method(s) enter its code, e.g. %s", e.label.c_str(), e.shared, g_up_check.other_label(i).c_str());
    }
    if (!g_up_check.unique(0)) { logf("throw kd: replay upload: OFF (bBattleFlow.startSendFightEnd not hooked): every match's upload stays the game's own"); return; }
    const std::string why = upload_fields();
    if (!why.empty()) { logf("throw kd: replay upload: OFF (%s): every match's upload stays the game's own", why.c_str()); return; }
    if (g_up_check.unique(1)) {
        const auto ps = g_up_check.method(1)->get_params();
        U.req_args = ps.size() == 4 && td_name(reinterpret_cast<TD*>(ps[0].t)) == "System.String" && td_name(reinterpret_cast<TD*>(ps[1].t)) == "System.String" &&
                     td_name(reinterpret_cast<TD*>(ps[2].t)) == "System.String" && td_name(reinterpret_cast<TD*>(ps[3].t)) == "System.Byte[]";
    }
    const bool net = g_up_check.unique(1) && g_up_check.unique(2) && g_up_check.method(1)->add_hook(pre_upload_req, hook_post_pass, false) != 0 &&
                     g_up_check.method(2)->add_hook(pre_match_setup, hook_post_pass, false) != 0;
    if (g_up_check.method(0)->add_hook(pre_fight_end, hook_post_pass, false) == 0) {
        logf("throw kd: replay upload: OFF (bBattleFlow.startSendFightEnd's hook refused): every match's upload stays the game's own");
        return;
    }
    g_up_net.store(net);
    g_up_on.store(true);
    logf("throw kd: replay upload: ready (bBattleFlow.startSendFightEnd: IsUploadUser read at every online match's end, set to false only in a "
         "Test Room match the input handshake applied; safety net BattleUploadManager.Reqeust + OnlineMatchParma.Setup %s%s)",
         net ? "hooked" : "NOT hooked (the write alone)", U.req_args ? "" : "; Reqeust's arguments not as read: not read");
}

// Each frame (game thread): once the code check is done, the hooks (once)
void upload_frame() {
    if (!U.started || U.done || !g_up_check.done()) return;
    try { upload_install(); } catch (...) { U.done = true; up_off("an exception while its hooks were installed"); }
}
}  // namespace

void install_hooks() {
    try { install_protection(); } catch (...) { logf("throw kd: Throw Protection off: an exception while its hooks were installed"); }
    try { install_distance(); } catch (...) { logf("throw kd: Throw Distance off: an exception while its hook was installed"); }
    rawdr::install_hooks();         // Parry Drive Rush Specials' input check (raw_dr.cpp)
    hs::install_hooks();            // the Test Room's input handshake (handshake.cpp)
    try { upload_start(); } catch (...) { up_off("an exception while its methods were looked up"); }   // the replay upload (above)
    if (g_dist_online.load() < 0) g_dist_online.store(sanitize_dist(costumes::throw_dist_online()));
    if (g_rdr_online.load() < 0) g_rdr_online.store(rawdr::sanitize(costumes::raw_dr_online()));
    g_slots.store(sanitize_slots(costumes::test_room_slots()));
    if (g_frames_online.load() < 0) g_frames_online.store(sanitize(costumes::throw_kd_online()));
    if (g_prot_online.load() < 0) g_prot_online.store(sanitize_prot(costumes::throw_prot_online()));
    std::string why;
    bool ok = false;
    try { ok = room_types(why); } catch (...) { why = "an exception while its types were looked up"; }
    if (!ok) { logf("throw kd: Test Room off: %s", why.c_str()); return; }
    auto* tdb = api().tdb();
    TD* auth = tdb->find_type("app.network.api.HatoClientAPI.Api.Auth");
    TD* room = tdb->find_type("app.network.rpc.CustomRoomSessionRpc.Room");
    Method* ticket = auth ? method_of(auth, "PostCustomRoomTicket", 3) : nullptr;
    Method* change = room ? method_of(room, "RuleChangeReq", 2) : nullptr;
    Method* view = method_of(R.table, "SetCabinetView", 4);
    if (!ticket || !change || !view) {
        logf("throw kd: Test Room off: a method is missing (Auth.PostCustomRoomTicket %d, Room.RuleChangeReq %d, "
             "UIPartsCustomRoomSimpleTable.SetCabinetView %d)", ticket != nullptr, change != nullptr, view != nullptr);
        return;
    }
    R.ticket_arg = ticket->is_static() ? 1 : 2;
    const int hooked = hook_all(R.ccp, "InitControl", pre_screen<0>, post_screen<0>) +
                       hook_all(R.ccp, "BeforeShowObject", pre_screen<1>, post_screen<1>) +
                       hook_all(R.ccp, "SetDefaultSetting", pre_screen<2>, post_screen<2>) +
                       hook_all(R.ccp, "GetCreateSetting", pre_save, post_save) +
                       hook_all(auth, "PostCustomRoomTicket", pre_ticket, nullptr) +
                       hook_all(room, "RuleChangeReq", pre_rule_change, nullptr) +
                       hook_all(R.table, "SetCabinetView", pre_table, post_table);
    if (R.view_ok) {
        const int vh = hook_all(R.mode_group, "ChangePattern", pre_pattern, post_pattern) + hook_all(R.mode_group, "SetSingleSetting", pre_fill, post_fill);
        const int rh = hook_all(R.text_list, "SetFocusIndex", pre_row<0>, nullptr) + hook_all(R.text_list, "AddSelectIndex", pre_row<1>, nullptr) +
                       hook_all(R.text_list, "SubSelectIndex", pre_row<2>, nullptr);
        logf("throw kd: Test Room: View Room Settings: %d hook(s) (ModeGroup.ChangePattern, SetSingleSetting; its setting %s %s), %d on its rows "
             "(UIPartsTextList.SetFocusIndex, AddSelectIndex, SubSelectIndex: the log only); OverrideSetting %s; inside a room only "
             "(CustomRoomManager.RoomInfo), Create Room untouched", vh, R.mode_setting_vt ? "a struct of" : "a class",
             R.mode_setting_vt ? strf("%u bytes", R.mode_setting->get_valuetype_size()).c_str() : "", rh, R.ccp_override ? "read" : "missing");
    }
    g_room_ready.store(true);
    logf("throw kd: Test Room ready (%d hook(s): the room settings screen, its save, the room's ticket, room settings changes, the "
         "lobby's table); settings.json's slot(s): Test Room %s, Training Test Room %s", hooked, slot_letters(g_slots.load() & 0xFu).c_str(),
         slot_letters(g_slots.load() >> 4).c_str());
}

void frame() {
    twopc::frame();                                   // the 2-PC diagnostics' seat probe (settings.json "two_pc_diag", read only)
    upload_frame();                                   // the replay upload's hooks, once its code check is done
    if (g_slots_dirty.exchange(false)) costumes::set_test_room_slots(static_cast<int>(g_slots.load()));
    if (g_off) return;
    int n = g_frames.load(std::memory_order_relaxed);
    if (n < 0) {                                      // the first frame: settings.json (the Options row tells it from then on)
        n = sanitize(costumes::throw_kd());
        g_frames.store(n);
        if (n) logf("throw kd: Throw Knockdown -%d F (settings.json)", n);
        if (g_frames_online.load() < 0) g_frames_online.store(sanitize(costumes::throw_kd_online()));
        if (const int on = g_frames_online.load(); on > 0) logf("throw kd: Throw Knockdown Online -%d F (settings.json; the rooms this player creates)", on);
        else logf("throw kd: Throw Knockdown Online Off (settings.json; the rooms this player creates: marked, nothing changed)");
        if (g_prot.load() < 0) g_prot.store(sanitize_prot(costumes::throw_prot()));
        if (g_prot_online.load() < 0) g_prot_online.store(sanitize_prot(costumes::throw_prot_online()));
        logf("throw kd: Throw Protection %s, Throw Protection Online %s (settings.json)",
             g_prot.load() > 0 ? strf("%d F", g_prot.load()).c_str() : "Game", g_prot_online.load() > 0 ? strf("%d F", g_prot_online.load()).c_str() : "Game");
        if (g_dist_row.load() < 0) g_dist_row.store(sanitize_dist(costumes::throw_dist()));
        if (g_dist_online.load() < 0) g_dist_online.store(sanitize_dist(costumes::throw_dist_online()));
        logf("throw kd: Throw Distance %s, Throw Distance Online %s (settings.json)",
             g_dist_row.load() > 0 ? strf("+%d cm", g_dist_row.load()).c_str() : "Game",
             g_dist_online.load() > 0 ? strf("+%d cm", g_dist_online.load()).c_str() : "Game");
        if (g_rdr_online.load() < 0) g_rdr_online.store(rawdr::sanitize(costumes::raw_dr_online()));
        logf("throw kd: Parry Drive Rush Specials %s, Parry Drive Rush Specials Online %s (settings.json)", rawdr::row() > 0 ? "Blocked" : "Game",
             g_rdr_online.load() > 0 ? "Blocked" : "Game");
    }
    try {
        // the row Off and nothing patched: only a Test Room match's replay, an online battle (a Test Room) or a Training (a room's
        // training area) may want it (a byte or two read once the part is ready)
        // (Throw Protection: its row On, or in force now: the gate runs, so it is turned off the frame it is no longer wanted)
        if (n == 0 && !active() && g_replay_n.load(std::memory_order_relaxed) <= 0 && g_replay_p.load(std::memory_order_relaxed) <= 0 &&
            g_prot.load(std::memory_order_relaxed) <= 0 && g_tp.load(std::memory_order_relaxed) <= 0 &&
            g_dist_row.load(std::memory_order_relaxed) <= 0 && g_dist.load(std::memory_order_relaxed) <= 0 && g_replay_d.load(std::memory_order_relaxed) <= 0 &&
            rawdr::row() <= 0 && !rawdr::active() && g_replay_r.load(std::memory_order_relaxed) <= 0 &&
            !(room_on() && (online_now() || mode_now() == kModeTraining)))
            return;
        step(n);
    } catch (...) {
        go_off("an exception while reading or writing the battle's data");
    }
}

} // namespace slots::throwkd
