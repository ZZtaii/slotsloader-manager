// SF6 Slots — native plugin: Options' "Parry Drive Rush Specials" row (settings.json "raw_dr", Wael 15/12): no special move out of a
// RAW Drive Rush (the dash out of Drive Parry); a Drive Rush cancelled from a normal is not affected. The rules, what the game does
// and why the raw Drive Rush's keys get a copy of their group: raw_dr_logic.hpp.
//
// Game thread only. throw_kd.cpp's step (main.cpp's frame list, LateUpdateBehavior) decides each frame whether it is wanted, with
// the Throw rows' gates (offline Training and Versus with the row on; never online, never inside a Custom Room: rule 1), and calls
// update(). Wanted, the first frame the battle's two fighters are seen (the round's intro: no Drive Rush can start before the
// fight), for each fighter:
//   - its trigger table (gBattle.Command.mpBCMResource[side].pTrigger: references to BCM.TRIGGER objects, a class, read at the
//     type database's offsets; two slots checked against System.Array.GetValue): its raw Drive Rush's actions (DRIVE_STEP_P,
//     function 13) and its specials (its command grabs left out: allowed, raw_dr_logic.hpp);
//   - each of those actions in its character bank (throw_kd.cpp's bank_actions: every style): the CharacterAsset.TriggerKeys and
//     the groups they open. A group holding specials is copied without them into the fighter's group dictionary (mpBCMResource
//     [side].pTrgGrp, Dictionary<Int32, BCM.TRIGGER_GROUP>: set_Item with the struct by address) under a new number (copy_id),
//     read back and compared; then the keys' TriggerGroup is written with that number (each key held: never freed under us).
// Both fighters or neither (a key a mirror match shares needs the copy in both dictionaries). One log line when it is in force.
// Not wanted (the row Game, the battle over, another mode, an online battle...): the keys' numbers put back first, then the copies
// removed, and the check line told. Other fighters, or their data built again (a new character in Training): put back, done again.
// While in force, each frame: the keys and the copies looked at again (a key off its copy, a copy gone: everything given back, done
// again); each fighter's action read (its Engine.get_ActionID, nothing written): a raw Drive Rush seen ending is told with the
// action it went to (a special there is a failure, said so) and counted for the check line.
// A type, field or layout not as read: nothing changed, off until the game restarts, said once.
#include "slots.hpp"
#include "raw_dr.hpp"
#include "raw_dr_logic.hpp"
#include "throw_kd.hpp"

#include <algorithm>
#include <array>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace slots::rawdr {
namespace {

constexpr uintptr_t kArrCount = 0x1C, kArrData = 0x20;     // a managed array: its length, its first element (throw_kd.cpp's)

std::atomic<int> g_row{-1};
bool g_off = false;

std::string strf(const char* f, ...) {
    char buf[1024];
    va_list a;
    va_start(a, f);
    vsnprintf(buf, sizeof buf, f, a);
    va_end(a);
    return buf;
}
template <class V> V rd(uintptr_t a) { V v; std::memcpy(&v, reinterpret_cast<const void*>(a), sizeof v); return v; }
std::string td_name(TD* td) { return td ? td->get_full_name() : std::string("?"); }
int64_t read_sint(const void* p, int size) {
    if (!p) return -1;
    if (size == 1) return *static_cast<const int8_t*>(p);
    if (size == 2) { int16_t v; std::memcpy(&v, p, 2); return v; }
    int32_t v; std::memcpy(&v, p, 4); return v;
}

// ---- the types, looked up once by name ----
struct Types {
    bool tried = false, ok = false;
    std::string why;
    API::Field* gb_command = nullptr;          // gBattle.Command (app.sCommand, static)
    uintptr_t slot = 0;
    API::Field* f_res = nullptr;               // app.sCommand.mpBCMResource (BCM.RESOURCE[], one per player)
    API::Field* f_trg = nullptr;               // BCM.RESOURCE.pTrigger (BCM.TRIGGER[], structs)
    API::Field* f_grp = nullptr;               // BCM.RESOURCE.pTrgGrp (Dictionary<Int32, BCM.TRIGGER_GROUP>)
    TD* trigger = nullptr;                     // BCM.TRIGGER: a class (pTrigger holds references; read live 15/12: category_flags +0x30,
                                               // action_id +0x64, function_id +0x6E)
    API::Field* f_cat = nullptr, *f_fn = nullptr, *f_act = nullptr;   // BCM.TRIGGER.category_flags, function_id, action_id
    int fn_size = 0;
    TD* group = nullptr;
    uint32_t grp_size = 0;
    API::Field* f_flag = nullptr;              // BCM.TRIGGER_GROUP.Flag (BCM.TRIGGER_FLAG)
    API::Field* f_w[4] = {};                   // BCM.TRIGGER_FLAG.flag0 .. flag3
    TD* key = nullptr;                         // CharacterAsset.TriggerKey
    API::Field* f_kgroup = nullptr;            // its TriggerGroup (Int32)
    Method* arr_len = nullptr, *arr_get = nullptr;
} T;

bool types() {
    if (T.tried) return T.ok;
    T.tried = true;
    auto fail = [](const std::string& w) { if (T.why.empty()) T.why = w; };
    auto* tdb = api().tdb();
    TD* gb = tdb->find_type("gBattle");
    TD* cmd = tdb->find_type("app.sCommand");
    TD* res = tdb->find_type("BCM.RESOURCE");
    TD* flag = tdb->find_type("BCM.TRIGGER_FLAG");
    TD* arr = tdb->find_type("System.Array");
    T.trigger = tdb->find_type("BCM.TRIGGER");
    T.group = tdb->find_type("BCM.TRIGGER_GROUP");
    T.key = tdb->find_type("CharacterAsset.TriggerKey");
    if (!gb || !cmd || !res || !flag || !arr || !T.trigger || !T.group || !T.key) {
        fail(strf("a type is missing (gBattle %d, app.sCommand %d, BCM.RESOURCE %d, BCM.TRIGGER_FLAG %d, System.Array %d, BCM.TRIGGER %d, "
                  "BCM.TRIGGER_GROUP %d, CharacterAsset.TriggerKey %d)", gb != nullptr, cmd != nullptr, res != nullptr, flag != nullptr,
                  arr != nullptr, T.trigger != nullptr, T.group != nullptr, T.key != nullptr));
        return false;
    }
    if (T.trigger->is_valuetype()) fail("BCM.TRIGGER is a struct, read a class (pTrigger holds references)");
    if (!T.group->is_valuetype() || !flag->is_valuetype()) fail("BCM.TRIGGER_GROUP / TRIGGER_FLAG are not both structs (read so)");
    if (T.key->is_valuetype()) fail("CharacterAsset.TriggerKey is a struct, read a class");
    T.gb_command = gb->find_field("Command");
    if (!T.gb_command || !T.gb_command->is_static() || td_name(T.gb_command->get_type()) != "app.sCommand") fail("gBattle.Command is not a static app.sCommand");
    T.f_res = field_of(cmd, "mpBCMResource");
    T.f_trg = field_of(res, "pTrigger");
    T.f_grp = field_of(res, "pTrgGrp");
    T.f_cat = field_of(T.trigger, "category_flags");
    T.f_fn = field_of(T.trigger, "function_id");
    T.f_act = field_of(T.trigger, "action_id");
    T.f_flag = field_of(T.group, "Flag");
    const char* wn[4] = { "flag0", "flag1", "flag2", "flag3" };
    for (int k = 0; k < 4; ++k) T.f_w[k] = field_of(flag, wn[k]);
    T.f_kgroup = field_of(T.key, "TriggerGroup");
    if (!T.f_res || !T.f_trg || !T.f_grp || !T.f_cat || !T.f_fn || !T.f_act || !T.f_flag || !T.f_w[0] || !T.f_w[1] || !T.f_w[2] || !T.f_w[3] || !T.f_kgroup) {
        fail(strf("a field is missing (sCommand.mpBCMResource %d, RESOURCE.pTrigger %d / pTrgGrp %d, TRIGGER.category_flags %d / function_id %d / "
                  "action_id %d, TRIGGER_GROUP.Flag %d, TRIGGER_FLAG.flag0..3 %d, TriggerKey.TriggerGroup %d)", T.f_res != nullptr, T.f_trg != nullptr,
                  T.f_grp != nullptr, T.f_cat != nullptr, T.f_fn != nullptr, T.f_act != nullptr, T.f_flag != nullptr,
                  T.f_w[0] && T.f_w[1] && T.f_w[2] && T.f_w[3], T.f_kgroup != nullptr));
        return false;
    }
    auto is = [](API::Field* f, const char* t) { return td_name(f->get_type()) == t; };
    if (!is(T.f_cat, "System.UInt64")) fail("BCM.TRIGGER.category_flags is a " + td_name(T.f_cat->get_type()) + ", read a UInt64");
    if (!is(T.f_act, "System.Int32")) fail("BCM.TRIGGER.action_id is a " + td_name(T.f_act->get_type()) + ", read an Int32");
    T.fn_size = throwkd::int_size_of(T.f_fn->get_type());
    if (!T.fn_size) fail("BCM.TRIGGER.function_id is a " + td_name(T.f_fn->get_type()) + ", not an integer");
    if (T.f_flag->get_type() != flag) fail("BCM.TRIGGER_GROUP.Flag is a " + td_name(T.f_flag->get_type()) + ", read a BCM.TRIGGER_FLAG");
    for (int k = 0; k < 4; ++k)
        if (!is(T.f_w[k], "System.UInt64")) fail(strf("BCM.TRIGGER_FLAG.%s is not a UInt64", wn[k]));
    if (!is(T.f_kgroup, "System.Int32")) fail("CharacterAsset.TriggerKey.TriggerGroup is a " + td_name(T.f_kgroup->get_type()) + ", read an Int32");
    T.grp_size = T.group->get_valuetype_size();
    if (T.grp_size < 33 || T.grp_size > sizeof(Ret{}.bytes)) fail(strf("BCM.TRIGGER_GROUP is %u bytes: not as read", T.grp_size));
    // the TRIGGER_FLAG inside the group's value, its 4 words inside the flag: where the group's bytes hold them, never past them
    const uint32_t flag_at = T.f_flag->get_offset_from_fieldptr();
    for (int k = 0; k < 4; ++k)
        if (flag_at + T.f_w[k]->get_offset_from_fieldptr() + 8 > T.grp_size) fail(strf("TRIGGER_FLAG.%s lies past TRIGGER_GROUP's %u bytes", wn[k], T.grp_size));
    T.arr_len = method_of(arr, "get_Length", 0);
    T.arr_get = method_of(arr, "GetValue(System.Int32)", 1);
    if (!T.arr_len || !T.arr_get) fail("System.Array.get_Length / GetValue missing");
    T.ok = T.why.empty();
    if (T.ok)
        logf("raw dr: types as read: BCM.TRIGGER a class (category_flags +0x%X, function_id +0x%X, %d byte(s), action_id +0x%X), "
             "TRIGGER_GROUP %u bytes (Flag +0x%X in the value, flag0..3 +0x%X +0x%X +0x%X +0x%X in the flag), CharacterAsset.TriggerKey.TriggerGroup "
             "+0x%X: ready", T.f_cat->get_offset_from_base(), T.f_fn->get_offset_from_base(), T.fn_size, T.f_act->get_offset_from_base(), T.grp_size,
             T.f_flag->get_offset_from_fieldptr(), T.f_w[0]->get_offset_from_fieldptr(), T.f_w[1]->get_offset_from_fieldptr(),
             T.f_w[2]->get_offset_from_fieldptr(), T.f_w[3]->get_offset_from_fieldptr(), T.f_kgroup->get_offset_from_base());
    return T.ok;
}

// ---- reads ----
// gBattle.Command's BCM.RESOURCE[] (raw, as the type database places it)
uintptr_t resources() {
    if (!T.slot) T.slot = reinterpret_cast<uintptr_t>(T.gb_command->get_data_raw(nullptr, false));
    const uintptr_t cmd = T.slot ? rd<uintptr_t>(T.slot) : 0;
    if (!cmd || !alive(reinterpret_cast<Obj*>(cmd))) return 0;
    const uintptr_t a = rd<uintptr_t>(reinterpret_cast<uintptr_t>(T.f_res->get_data_raw(reinterpret_cast<void*>(cmd), false)));
    return a && alive(reinterpret_cast<Obj*>(a)) ? a : 0;
}
// A player's BCM.RESOURCE, raw (each frame, compared only; resource() checks the layout against System.Array)
uintptr_t resource_raw(int side) {
    const uintptr_t a = resources();
    if (!a || rd<int32_t>(a + kArrCount) <= side) return 0;
    return rd<uintptr_t>(a + kArrData + 8 * static_cast<uintptr_t>(side));
}
Obj* resource(int side, std::string& why) {
    const uintptr_t a = resources();
    if (!a) { why = "no gBattle.Command.mpBCMResource"; return nullptr; }
    Obj* arr = reinterpret_cast<Obj*>(a);
    const Ret rl = call(T.arr_len, arr);
    const int32_t n = rl.exception_thrown ? -1 : static_cast<int32_t>(rl.dword);
    if (n <= side || n != rd<int32_t>(a + kArrCount)) { why = strf("mpBCMResource holds %d (raw %d)", n, rd<int32_t>(a + kArrCount)); return nullptr; }
    const Ret r = call(T.arr_get, arr, { arg_i32(side) });
    Obj* v = !r.exception_thrown && r.ptr ? reinterpret_cast<Obj*>(r.ptr) : nullptr;
    if (!alive(v)) { why = strf("mpBCMResource[%d] is empty", side); return nullptr; }
    if (reinterpret_cast<uintptr_t>(v) != resource_raw(side)) { why = "mpBCMResource is not laid out as an array of objects"; return nullptr; }
    return v;
}
uintptr_t dict_raw(uintptr_t res) {
    return res ? rd<uintptr_t>(reinterpret_cast<uintptr_t>(T.f_grp->get_data_raw(reinterpret_cast<void*>(res), false))) : 0;
}

// The trigger table (index = trigger number): pTrigger holds references (BCM.TRIGGER is a class), an empty slot null; each row's
// fields at the type's offsets. Two slots (the first raw Drive Rush's, else 0, and the last read) checked against GetValue: the
// same object, else the layout is told, never used
bool read_triggers(Obj* res, std::vector<Trg>& out, std::string& why) {
    Obj* a = *static_cast<Obj**>(T.f_trg->get_data_raw(res, false));
    if (!alive(a)) { why = "no pTrigger"; return false; }
    const Ret rl = call(T.arr_len, a);
    const int32_t n = rl.exception_thrown ? -1 : static_cast<int32_t>(rl.dword);
    const uintptr_t base = reinterpret_cast<uintptr_t>(a);
    if (n <= 0 || n > 4096 || n != rd<int32_t>(base + kArrCount)) { why = strf("pTrigger holds %d (raw %d)", n, rd<int32_t>(base + kArrCount)); return false; }
    out.assign(static_cast<size_t>(std::min(n, kTriggers)), Trg{});
    std::vector<uintptr_t> rows(out.size(), 0);
    int bad_type = 0;
    for (size_t i = 0; i < out.size(); ++i) {
        const uintptr_t e = rd<uintptr_t>(base + kArrData + 8 * i);
        rows[i] = e;
        if (!e) continue;                                     // an empty trigger number
        Obj* o = reinterpret_cast<Obj*>(e);
        TD* td = alive(o) ? o->get_type_definition() : nullptr;
        if (td != T.trigger && !(td && td->is_derived_from(T.trigger))) { ++bad_type; continue; }
        uint64_t cat = 0;
        std::memcpy(&cat, T.f_cat->get_data_raw(o, false), 8);
        out[i] = Trg{ cat, static_cast<int>(read_sint(T.f_fn->get_data_raw(o, false), T.fn_size)),
                      static_cast<int>(read_sint(T.f_act->get_data_raw(o, false), 4)) };
    }
    if (bad_type) { why = strf("pTrigger: %d slot(s) hold something that is not a BCM.TRIGGER", bad_type); return false; }
    size_t first = 0;
    for (size_t i = 0; i < out.size(); ++i) if (is_parry_rush(out[i].cat, out[i].function)) { first = i; break; }
    for (const size_t check : { first, out.size() - 1 }) {
        const Ret r = call(T.arr_get, a, { arg_i32(static_cast<int32_t>(check)) });
        const uintptr_t got = !r.exception_thrown ? reinterpret_cast<uintptr_t>(r.ptr) : ~uintptr_t{0};
        if (got != rows[check]) {
            why = strf("pTrigger[%zu] read raw (0x%llX) is not its GetValue (0x%llX)", check, static_cast<unsigned long long>(rows[check]),
                       static_cast<unsigned long long>(got));
            return false;
        }
    }
    return true;
}

// The group dictionary of a player (Dictionary<Int32, BCM.TRIGGER_GROUP>)
struct Dict {
    Obj* d = nullptr;
    Method* has = nullptr, *get = nullptr, *set = nullptr, *rem = nullptr;
};
bool dict_of(Obj* res, Dict& out, std::string& why) {
    Obj* d = *static_cast<Obj**>(T.f_grp->get_data_raw(res, false));
    if (!alive(d)) { why = "no pTrgGrp"; return false; }
    TD* td = d->get_type_definition();
    out.d = d;
    out.has = method_of(td, "ContainsKey", 1);
    out.get = method_of(td, "get_Item", 1);
    out.set = method_of(td, "set_Item", 2);
    out.rem = method_of(td, "Remove", 1);
    if (!out.has || !out.get || !out.set || !out.rem) { why = td_name(td) + ": ContainsKey / get_Item / set_Item / Remove missing"; return false; }
    if (out.get->get_return_type() != T.group) { why = td_name(td) + ".get_Item gives a " + td_name(out.get->get_return_type()) + ", read a BCM.TRIGGER_GROUP"; return false; }
    const auto ps = out.has->get_params();
    const std::string kt = ps.size() == 1 && ps[0].t ? td_name(reinterpret_cast<TD*>(ps[0].t)) : std::string("?");
    if (kt != "System.Int32" && kt != "System.UInt32") { why = td_name(td) + "'s keys are " + kt + ", read Int32"; return false; }
    return true;
}
bool has(const Dict& d, int id) {
    const Ret r = call(d.has, d.d, { arg_i32(id) });
    return !r.exception_thrown && r.byte != 0;
}
using GroupBytes = std::array<uint8_t, sizeof(Ret{}.bytes)>;
Flags flags_of(const GroupBytes& b) {
    Flags f;
    void* fp = T.f_flag->get_data_raw(const_cast<uint8_t*>(b.data()), true);
    for (int k = 0; k < 4; ++k) std::memcpy(&f.w[k], T.f_w[k]->get_data_raw(fp, true), 8);
    return f;
}
void put_flags(GroupBytes& b, const Flags& f) {
    void* fp = T.f_flag->get_data_raw(b.data(), true);
    for (int k = 0; k < 4; ++k) std::memcpy(T.f_w[k]->get_data_raw(fp, true), &f.w[k], 8);
}
bool get_group(const Dict& d, int id, GroupBytes& out) {
    if (!has(d, id)) return false;
    const Ret r = call(d.get, d.d, { arg_i32(id) });
    if (r.exception_thrown) return false;
    out.fill(0);
    std::memcpy(out.data(), r.bytes.data(), T.grp_size);
    return true;
}
bool put_group(const Dict& d, int id, GroupBytes& b) { return !call(d.set, d.d, { arg_i32(id), b.data() }).exception_thrown; }
bool remove_group(const Dict& d, int id) { return !call(d.rem, d.d, { arg_i32(id) }).exception_thrown; }
int max_key(const Dict& d) {
    int m = -1;
    for (int id = 0; id < kGroupProbe; ++id) if (has(d, id)) m = id;
    return m;
}

int action_id(Obj* player) {
    Obj* eng = throwkd::action_engine(player);
    if (!eng) return -1;
    static std::map<TD*, Method*> cache;
    TD* td = eng->get_type_definition();
    auto it = cache.find(td);
    if (it == cache.end()) it = cache.emplace(td, method_of(td, "get_ActionID", 0)).first;
    if (!it->second) return -1;
    const Ret r = call(it->second, eng);
    return r.exception_thrown ? -1 : static_cast<int32_t>(r.dword);
}

// ---- the follow-up's kara window: nBattle.cPlayer.checkCommandCondition refused (raw_dr_logic.hpp, "the follow-up's kara window") ----
// The hook reads, at each call, the game's state only: the cPlayer tested (`this`) and its mpActParam.Body (app.esports.AP_Action:
// ActionID, PreActionID, ActionFrame). It compares them with the fighter's tables read before the fight from the game's data (the same
// on both PCs), never changed while the battle runs. Nothing is kept from one call to the next but the log's counters: the same frame
// decides the same on both PCs, and again in a rollback.
struct Hop {                                        // a field reached from an object: inside it (a struct) or through a reference
    uint32_t off = 0;
    bool inl = false;
    uintptr_t from(uintptr_t obj) const { return !obj ? 0 : inl ? obj + off : rd<uintptr_t>(obj + off); }
};
struct HookTypes {
    bool ok = false;
    std::string why;
    Hop actparam, body;
    uint32_t o_id = 0, o_pre = 0, o_frame = 0;      // in AP_Action
    API::Field* f_kcond = nullptr;                  // CharacterAsset.TriggerKey.ConditionFlag (UInt32)
} H;
struct Arm {
    uintptr_t pl = 0;
    int side = 0;
    std::string name;
    std::vector<int> rush;                          // its raw Drive Rush actions
    Flags specials;
    std::vector<Window> win;                        // its follow-ups' kara windows, sorted by action
    std::vector<Trg> trg;
};
std::atomic<const Arm*> g_arm[2];
std::vector<std::unique_ptr<Arm>> g_arms;           // the arms published, retired at give-back (a hook may still hold one: freed later)
std::vector<std::unique_ptr<Arm>> g_arms_retired;
std::atomic<int> g_refused[2], g_refused_calls[2];  // refusals since the patch: told ones, calls (the check line)
std::atomic<int> g_burst{0};                        // refused calls in the last 60 frames (the circuit breaker)
std::atomic<bool> g_hook_off{false};
std::atomic<uint64_t> g_said[2];                    // the last refusal told per side (trigger, action, frame): told once
int g_burst_frames = 0;
constexpr int kBurstMax = 600;                      // a kara refused is a few calls (frames 0-1, x the rollbacks): 600 in 60 frames is
                                                    // something not as read

// The action running, the one before it, its frame (whole frames), from AP_Action; false when a reference on the way is empty
bool read_action(uintptr_t self, int& id, int& pre, int& frame) {
    const uintptr_t body = H.body.from(H.actparam.from(self));
    if (!body) return false;
    id = rd<int32_t>(body + H.o_id);
    pre = rd<int32_t>(body + H.o_pre);
    frame = rd<int32_t>(body + H.o_frame) >> 16;    // via.sfix: 16 fraction bits
    return true;
}

struct CcCall { uintptr_t self; int trg; };
thread_local std::vector<CcCall> tl_cc;
int pre_cc(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (tl_cc.size() > 64) tl_cc.clear();           // (a post never called: the stack stays small)
    CcCall c{ 0, -1 };
    if (!g_hook_off.load(std::memory_order_relaxed) && argc >= 3 && argv[1] &&
        (g_arm[0].load(std::memory_order_acquire) || g_arm[1].load(std::memory_order_acquire))) {
        c.self = reinterpret_cast<uintptr_t>(argv[1]);
        c.trg = static_cast<int32_t>(reinterpret_cast<uintptr_t>(argv[2]) & 0xFFFFFFFFu);
    }
    tl_cc.push_back(c);
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
void post_cc(void** ret_val, REFrameworkTypeDefinitionHandle, unsigned long long) {
    if (tl_cc.empty()) return;
    const CcCall c = tl_cc.back();
    tl_cc.pop_back();
    if (!c.self || !ret_val || (reinterpret_cast<uintptr_t>(*ret_val) & 0xFF) == 0) return;   // not armed, or the game said no itself
    const Arm* a = nullptr;
    for (int s = 0; s < 2; ++s)
        if (const Arm* x = g_arm[s].load(std::memory_order_acquire); x && x->pl == c.self) a = x;
    if (!a || c.trg < 0 || c.trg >= kTriggers || !a->specials.test(c.trg)) return;            // not one of ours, not a special
    int id = -1, pre = -1, frame = -1;
    if (!read_action(c.self, id, pre, frame) || !refuse(a->rush, a->win, true, id, pre, frame)) return;
    *ret_val = reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(*ret_val) & ~static_cast<uintptr_t>(0xFF));   // false: the game's "no"
    g_refused_calls[a->side].fetch_add(1, std::memory_order_relaxed);
    g_burst.fetch_add(1, std::memory_order_relaxed);
    const uint64_t key = (static_cast<uint64_t>(c.trg) << 48) | (static_cast<uint64_t>(frame & 0xFFFF) << 32) | static_cast<uint32_t>(id);
    if (g_said[a->side].exchange(key, std::memory_order_relaxed) == key) return;               // (the same refusal again: a rollback)
    g_refused[a->side].fetch_add(1, std::memory_order_relaxed);
    const Trg& t = a->trg[static_cast<size_t>(c.trg)];
    const Window* w = window_of(a->win, id);
    logf("raw dr: P%d (%s) REFUSED trigger %d (%s, action %d) at frame %d of action %d, started out of raw Drive Rush %d (its kara window: "
         "frames 0..%d)", a->side + 1, a->name.c_str(), c.trg, kind_of(t.cat, t.function), t.action, frame, id, pre, w ? w->end : -1);
}

// Once, at start (throw_kd.cpp's install_hooks): the types as named, else the input check is never armed (the data change stays)
void install_check() {
    auto* tdb = api().tdb();
    auto fail = [](const std::string& w) { if (H.why.empty()) H.why = w; };
    TD* work = tdb->find_type("nBattle.cWork");
    TD* pl = tdb->find_type("nBattle.cPlayer");
    TD* ap = tdb->find_type("app.esports.ActionParam");
    TD* act = tdb->find_type("app.esports.AP_Action");
    TD* key = tdb->find_type("CharacterAsset.TriggerKey");
    if (!work || !pl || !ap || !act || !key) {
        logf("raw dr: the input check off: a type is missing (cWork %d, cPlayer %d, ActionParam %d, AP_Action %d, TriggerKey %d)", work != nullptr,
             pl != nullptr, ap != nullptr, act != nullptr, key != nullptr);
        return;
    }
    auto need = [&](TD* td, const char* name, const char* type_name) -> API::Field* {
        API::Field* f = field_of(td, name);
        if (!f) { fail(strf("%s.%s missing", td_name(td).c_str(), name)); return nullptr; }
        if (type_name && td_name(f->get_type()) != type_name)
            fail(strf("%s.%s is a %s, read a %s", td_name(td).c_str(), name, td_name(f->get_type()).c_str(), type_name));
        return f;
    };
    // a field holding an object of type `want`: through a reference (a class) or inside (a struct)
    auto hop = [&](TD* owner, const char* name, TD* want, Hop& out) {
        API::Field* f = need(owner, name, nullptr);
        if (!f) return;
        if (f->get_type() != want) { fail(strf("%s.%s is a %s, read a %s", td_name(owner).c_str(), name, td_name(f->get_type()).c_str(), td_name(want).c_str())); return; }
        out.off = f->get_offset_from_base();
        out.inl = want->is_valuetype();
    };
    hop(work, "mpActParam", ap, H.actparam);
    if (H.actparam.inl) fail("cWork.mpActParam is a struct, read a class");
    hop(ap, "Body", act, H.body);
    auto off_in = [&](const char* name, const char* type_name) -> uint32_t {
        API::Field* f = need(act, name, type_name);
        return !f ? 0u : H.body.inl ? f->get_offset_from_fieldptr() : f->get_offset_from_base();
    };
    H.o_id = off_in("ActionID", "System.Int32");
    H.o_pre = off_in("PreActionID", "System.Int32");
    if (API::Field* fr = need(act, "ActionFrame", nullptr)) {
        if (!fr->get_type() || !fr->get_type()->is_valuetype() || fr->get_type()->get_valuetype_size() != 4)
            fail("AP_Action.ActionFrame is a " + td_name(fr->get_type()) + ", read a 4-byte sfix");
        H.o_frame = H.body.inl ? fr->get_offset_from_fieldptr() : fr->get_offset_from_base();
    }
    H.f_kcond = need(key, "ConditionFlag", "System.UInt32");
    if (!H.why.empty()) { logf("raw dr: the input check off: %s", H.why.c_str()); return; }
    const int hooked = hook_all(pl, "checkCommandCondition", pre_cc, post_cc);
    if (!hooked) { logf("raw dr: the input check off: nBattle.cPlayer.checkCommandCondition not hooked"); return; }
    H.ok = true;
    logf("raw dr: the input check ready (checkCommandCondition x%d; cWork.mpActParam +0x%X, ActionParam.Body %s +0x%X: ActionID +0x%X, "
         "PreActionID +0x%X, ActionFrame +0x%X)", hooked, H.actparam.off, H.body.inl ? "inside" : "a reference", H.body.off, H.o_id, H.o_pre, H.o_frame);
}

void retire_arms() {
    g_arm[0].store(nullptr, std::memory_order_release);
    g_arm[1].store(nullptr, std::memory_order_release);
    for (auto& a : g_arms) g_arms_retired.push_back(std::move(a));
    g_arms.clear();
    if (g_arms_retired.size() > 64) g_arms_retired.erase(g_arms_retired.begin(), g_arms_retired.begin() + 32);   // long unused
}

// ---- what is ours in the game's data ----
struct KeyRec { Obj* key; int32_t* field; int orig, now, action; };
struct GroupRec { int side; Dict dict; int id, orig, kept, total, grabs; };
struct Side {
    uintptr_t pl = 0, res = 0, dict = 0;
    std::string name;
    std::vector<Trg> trg;
    Flags follow_trg;                               // the triggers its raw Drive Rush's groups open, its specials out (the follow-ups)
    Table tab;
    Dict d;
    bool in_rush = false;
    int rush_action = -1, rush_seen = 0;
    Follow follow;                                  // the action the last raw Drive Rush went to, watched a few frames (the log)
    Tally tally;
};
struct Patch {
    bool on = false;
    std::string src;
    std::vector<KeyRec> keys;
    std::vector<GroupRec> groups;
    Side side[2];
    bool keys_held = true, copies_held = true;    // every look so far found them as written
} g;
uintptr_t g_failed[2] = {};                         // the fighters a patch failed for (said once; tried again for others)

std::string flags_text(const Flags& f, int limit = 40) {
    std::string s;
    int n = 0;
    for (int i = 0; i < kTriggers; ++i)
        if (f.test(i)) {
            if (n++ < limit) s += strf("%s%d", s.empty() ? "" : " ", i);
        }
    if (n > limit) s += strf(" ... (%d)", n);
    return s.empty() ? std::string("none") : s;
}

// The check line of each fighter, then everything ours back: the keys' numbers first (a key never names a copy its dictionary lacks),
// then the copies removed. `check`: the check line (not when a patch is only being undone halfway)
void give_back(const std::string& why, bool check = true) {
    if (check && g.on) {
        for (int s = 0; s < 2; ++s) {
            const Side& sd = g.side[s];
            std::string into;
            for (const auto& [to, times] : sd.tally.into) {
                const int t = trigger_of(sd.trg, to);
                into += strf("%s%d x%d (%s)", into.empty() ? "" : ", ", to, times,
                             t >= 0 ? strf("trigger %d, %s", t, kind_of(sd.trg[static_cast<size_t>(t)].cat, sd.trg[static_cast<size_t>(t)].function)).c_str()
                                    : "no trigger starts it");
            }
            std::string copies;
            for (const GroupRec& gr : g.groups)
                if (gr.side == s) copies += strf("%sgroup %d for its %d (%d of %d triggers)", copies.empty() ? "" : ", ", gr.id, gr.orig, gr.kept, gr.total);
            const Arm* arm = g_arm[s].load();
            logf("raw dr check: P%d (%s): %d raw Drive Rush(es) seen ending%s%s; FAILURES %d (0 expected: %d straight into a special, %d special(s) "
                 "out of the follow-up's kara window); specials out of a follow-up: %d (%d within %d frames), later than its kara window %d (the "
                 "game's own: on hit / block); refused by the input check: %d (%d call(s))%s; %s; the keys on their copy at every look: %s, the "
                 "copies in the dictionary at every look: %s", s + 1, sd.name.c_str(), sd.tally.rushes, into.empty() ? "" : ", into ", into.c_str(),
                 sd.tally.failures(), sd.tally.into_special, sd.tally.follow_kara, sd.tally.follow_special, sd.tally.follow_early, kFollowFrames,
                 sd.tally.follow_special - sd.tally.follow_kara, g_refused[s].load(), g_refused_calls[s].load(),
                 !H.ok ? " (the input check is not installed: see the start of the log)" : g_hook_off.load() ? " (the input check is OFF: see above)"
                 : !arm ? " (the input check was not armed: see above)" : "",
                 copies.empty() ? "no copy" : copies.c_str(), g.keys_held ? "yes" : "NO", g.copies_held ? "yes" : "NO");
        }
    }
    retire_arms();                                  // the input check first: every special the game's own again
    size_t keys = 0, keys_moved = 0, copies = 0;
    for (KeyRec& k : g.keys) {
        if (!alive(k.key)) continue;
        if (*k.field == k.now) { *k.field = k.orig; ++keys; }
        else ++keys_moved;
        k.key->release();
    }
    for (GroupRec& gr : g.groups) {
        if (!alive(gr.dict.d)) continue;
        if (has(gr.dict, gr.id) && remove_group(gr.dict, gr.id)) ++copies;
        gr.dict.d->release();
    }
    if (g.on || keys || copies)
        logf("raw dr: given back (%s): %zu key(s) to their own group%s, %zu copy(ies) removed", why.c_str(), keys,
             keys_moved ? strf(", %zu found on another group (left as found)", keys_moved).c_str() : "", copies);
    g = Patch{};
}

// A follow-up's TriggerKeys in its bank (every style): frames, group (its triggers from the fighter's dictionary), ConditionFlag
bool follow_keys(const Side& sd, int action, std::vector<KeyWin>& out, std::map<int, Flags>& groups, std::string& why) {
    static std::map<TD*, std::pair<Method*, Method*>> frames_of;
    const std::vector<Obj*> acts = throwkd::bank_actions(reinterpret_cast<Obj*>(sd.pl), static_cast<uint32_t>(action), why);
    if (acts.empty()) { if (why.empty()) why = "not in its bank"; return false; }
    for (Obj* act : acts) {
        Obj* lists = get_obj(act, "Keys");
        const int nl = list_count(lists);
        for (int i = 0; i < nl && i < 4096; ++i) {
            Obj* lst = list_item(lists, i);
            const int nk = list_count(lst);
            for (int j = 0; j < nk && j < 4096; ++j) {
                Obj* k = list_item(lst, j);
                TD* kt = alive(k) ? k->get_type_definition() : nullptr;
                if (!kt || !(kt == T.key || kt->is_derived_from(T.key))) continue;
                auto it = frames_of.find(kt);
                if (it == frames_of.end()) it = frames_of.emplace(kt, std::make_pair(method_of(kt, "get_StartFrame", 0), method_of(kt, "get_EndFrame", 0))).first;
                if (!it->second.first || !it->second.second) { why = td_name(kt) + ".get_StartFrame / get_EndFrame missing"; return false; }
                const Ret rs = call(it->second.first, k), re = call(it->second.second, k);
                if (rs.exception_thrown || re.exception_thrown) { why = "a key's frames not read"; return false; }
                KeyWin w{ static_cast<int32_t>(rs.dword), static_cast<int32_t>(re.dword), {}, 0 };
                const int grp = *static_cast<int32_t*>(T.f_kgroup->get_data_raw(k, false));
                std::memcpy(&w.cond, H.f_kcond->get_data_raw(k, false), 4);
                auto gi = groups.find(grp);
                if (gi == groups.end()) {
                    GroupBytes b{};
                    gi = groups.emplace(grp, get_group(sd.d, grp, b) ? flags_of(b) : Flags{}).first;
                }
                w.group = gi->second;
                out.push_back(w);
            }
        }
    }
    return true;
}

// After the patch (game thread): each fighter's input check published: its follow-ups' kara windows read from its bank, its action
// read through AP_Action checked against the engine's; a check that fails leaves that fighter to the data change alone (told)
void arm_sides() {
    if (!H.ok) return;
    for (int s = 0; s < 2; ++s) { g_refused[s] = 0; g_refused_calls[s] = 0; g_said[s] = 0; }
    g_burst = 0;
    g_burst_frames = 0;
    if (g_hook_off.load()) { logf("raw dr: the input check stays OFF (see above): the data change alone"); return; }
    for (int s = 0; s < 2; ++s) {
        const Side& sd = g.side[s];
        std::string why;
        int id = -1, pre = -1, frame = -1;
        const int engine_action = action_id(reinterpret_cast<Obj*>(sd.pl));
        if (!read_action(sd.pl, id, pre, frame)) why = "its ActionParam.Body not reached";
        else if (id != engine_action) why = strf("AP_Action.ActionID reads %d, the engine's action is %d", id, engine_action);
        auto a = std::make_unique<Arm>();
        std::vector<int> actions;
        for (int t = 0; t < kTriggers && t < static_cast<int>(sd.trg.size()); ++t)
            if (sd.follow_trg.test(t) && sd.trg[static_cast<size_t>(t)].action >= 0) actions.push_back(sd.trg[static_cast<size_t>(t)].action);
        std::sort(actions.begin(), actions.end());
        actions.erase(std::unique(actions.begin(), actions.end()), actions.end());
        std::map<int, Flags> groups;
        std::string wins, none, longs, unread;
        for (int act : actions) {
            if (!why.empty()) break;
            if (std::find(sd.tab.rush.begin(), sd.tab.rush.end(), act) != sd.tab.rush.end()) continue;
            std::vector<KeyWin> keys;
            std::string w;
            if (!follow_keys(sd, act, keys, groups, w)) { unread += strf("%s%d (%s)", unread.empty() ? "" : ", ", act, w.c_str()); continue; }
            const Window win = kara_window(act, keys, sd.tab.specials);
            if (win.too_long) longs += strf("%s%d", longs.empty() ? "" : " ", act);
            if (win.end < 0) { if (!win.too_long) none += strf("%s%d", none.empty() ? "" : " ", act); continue; }
            wins += strf("%s%d 0-%d", wins.empty() ? "" : ", ", act, win.end);
            a->win.push_back(win);
        }
        if (why.empty() && a->win.empty()) why = "no follow-up with a kara window read";
        if (!why.empty()) {
            logf("raw dr: P%d (%s): the input check NOT armed: %s (the data change alone for this fighter)%s", s + 1, sd.name.c_str(), why.c_str(),
                 unread.empty() ? "" : strf("; not read: %s", unread.c_str()).c_str());
            continue;
        }
        a->pl = sd.pl;
        a->side = s;
        a->name = sd.name;
        a->rush = sd.tab.rush;
        a->specials = sd.tab.specials;
        a->trg = sd.trg;
        g_arm[s].store(a.get(), std::memory_order_release);
        const size_t n = a->win.size();
        g_arms.push_back(std::move(a));
        logf("raw dr: P%d (%s): the input check armed: no special in the kara window of an action started out of a raw Drive Rush (%zu "
             "follow-up(s): %s; no kara window: %s%s%s; action %d now, the engine's too)", s + 1, sd.name.c_str(), n, wins.c_str(),
             none.empty() ? "none" : none.c_str(), longs.empty() ? "" : strf("; a window longer than %d frames, left: %s", kKaraMaxEnd, longs.c_str()).c_str(),
             unread.empty() ? "" : strf("; not read: %s", unread.c_str()).c_str(), id);
    }
}

// The patch for the battle's two fighters; false: nothing of ours left in the game's data (said)
bool patch(uintptr_t pl0, uintptr_t pl1, const char* src) {
    const uintptr_t pls[2] = { pl0, pl1 };
    Patch p;
    p.src = src;
    std::string why;
    auto fail = [&](int s, const std::string& w) {
        logf("raw dr: P%d (%s): %s: nothing changed for this battle's fighters", s + 1, p.side[s].name.empty() ? "?" : p.side[s].name.c_str(), w.c_str());
        g_failed[0] = pl0;
        g_failed[1] = pl1;
        return false;
    };
    std::vector<KeyRec> keys[2];
    for (int s = 0; s < 2; ++s) {
        Side& sd = p.side[s];
        Obj* pl = reinterpret_cast<Obj*>(pls[s]);
        sd.pl = pls[s];
        sd.name = throwkd::fighter_name(pl);
        Obj* res = resource(s, why);
        if (!res) return fail(s, why);
        sd.res = reinterpret_cast<uintptr_t>(res);
        if (!read_triggers(res, sd.trg, why)) return fail(s, why);
        sd.tab = read_table(sd.trg);
        if (!dict_of(res, sd.d, why)) return fail(s, why);
        sd.dict = reinterpret_cast<uintptr_t>(sd.d.d);
        if (sd.tab.rush.empty()) return fail(s, "no raw Drive Rush trigger (DRIVE_STEP_P, function 13) in its table");
        if (!sd.tab.specials.count()) return fail(s, "no special in its table");
        for (int a : sd.tab.rush) {
            const std::vector<Obj*> acts = throwkd::bank_actions(pl, static_cast<uint32_t>(a), why);
            if (acts.empty()) return fail(s, strf("its raw Drive Rush action %d not read in its bank (%s)", a, why.empty() ? "not there" : why.c_str()));
            for (Obj* act : acts) {
                Obj* frames = get_obj(act, "Keys");
                const int nf = list_count(frames);
                for (int i = 0; i < nf && i < 4096; ++i) {
                    Obj* fk = list_item(frames, i);
                    const int nk = list_count(fk);
                    for (int j = 0; j < nk && j < 4096; ++j) {
                        Obj* k = list_item(fk, j);
                        TD* kt = alive(k) ? k->get_type_definition() : nullptr;
                        if (!kt || !(kt == T.key || kt->is_derived_from(T.key))) continue;
                        int32_t* f = static_cast<int32_t*>(T.f_kgroup->get_data_raw(k, false));
                        if (f) keys[s].push_back(KeyRec{ k, f, *f, *f, a });
                    }
                }
            }
        }
        if (keys[s].empty()) return fail(s, "no TriggerKey in its raw Drive Rush action(s)");
    }
    // the groups to copy: each one a raw Drive Rush key opens that holds a special of that fighter
    struct Want { int side, orig; GroupBytes bytes; Flags flags, kept; };
    std::vector<Want> want;
    std::vector<int> origs;
    for (int s = 0; s < 2; ++s)
        for (const KeyRec& k : keys[s]) {
            if (std::any_of(want.begin(), want.end(), [&](const Want& w) { return w.side == s && w.orig == k.orig; })) continue;
            Want w{ s, k.orig, {}, {}, {} };
            if (!get_group(p.side[s].d, k.orig, w.bytes)) return fail(s, strf("group %d (its raw Drive Rush's) is not in its dictionary", k.orig));
            w.flags = flags_of(w.bytes);
            w.kept = w.flags.without(p.side[s].tab.specials);
            for (int i = 0; i < 4; ++i) p.side[s].follow_trg.w[i] |= w.kept.w[i];
            if (w.kept == w.flags) continue;                  // no special in it: the key stays on it
            want.push_back(w);
            origs.push_back(k.orig);
        }
    if (want.empty()) return fail(0, "no special in the groups the raw Drive Rush opens (either fighter)");
    const int max_used = std::max(max_key(p.side[0].d), max_key(p.side[1].d));
    for (const Want& w : want) {
        const int id = copy_id(max_used, origs, w.orig);
        if (id < 0 || has(p.side[w.side].d, id)) return fail(w.side, strf("the copy's number %d is taken in its dictionary", id));
    }
    // written: the copies, each read back; then the keys (a key never names a number its dictionary lacks); all or nothing
    g = p;                                                    // (give_back undoes what is recorded so far)
    for (Want& w : want) {
        const int id = copy_id(max_used, origs, w.orig);
        GroupBytes b = w.bytes;
        put_flags(b, w.kept);
        const Dict& d = g.side[w.side].d;
        GroupBytes back{};
        if (!put_group(d, id, b) || !get_group(d, id, back) || flags_of(back) != w.kept) {
            if (has(d, id)) remove_group(d, id);
            give_back("a copy not read back as written", false);
            return fail(w.side, strf("group %d's copy as %d not read back as written", w.orig, id));
        }
        d.d->add_ref();
        g.groups.push_back(GroupRec{ w.side, d, id, w.orig, w.kept.count(), w.flags.count(), w.kept.with(g.side[w.side].tab.grabs).count() });
    }
    for (int s = 0; s < 2; ++s)
        for (const KeyRec& k : keys[s]) {
            if (std::any_of(g.keys.begin(), g.keys.end(), [&](const KeyRec& x) { return x.key == k.key; })) continue;   // (a mirror: one key)
            const auto it = std::find(origs.begin(), origs.end(), k.orig);
            if (it == origs.end()) continue;                  // its group has no special
            KeyRec r = k;
            r.now = copy_id(max_used, origs, k.orig);
            r.key->add_ref();
            *r.field = r.now;
            g.keys.push_back(r);
            if (*r.field != r.now) {
                give_back("a key not read back as written", false);
                return fail(s, "a key's TriggerGroup not read back as written");
            }
        }
    g.on = true;
    for (int s = 0; s < 2; ++s) {
        const Side& sd = g.side[s];
        std::string rush, ks, copies;
        for (int a : sd.tab.rush) rush += strf("%s%d", rush.empty() ? "" : " ", a);
        for (int t : sd.tab.rush_triggers) ks += strf("%s%d", ks.empty() ? "" : " ", t);
        int nkeys = 0;
        for (const KeyRec& k : g.keys) if (std::any_of(keys[s].begin(), keys[s].end(), [&](const KeyRec& x) { return x.key == k.key; })) ++nkeys;
        for (const GroupRec& gr : g.groups)
            if (gr.side == s) copies += strf("%sgroup %d -> %d (%d triggers, %d specials out (%d command grabs kept): %d left)", copies.empty() ? "" : "; ",
                                             gr.orig, gr.id, gr.total, gr.total - gr.kept, gr.grabs, gr.kept);
        logf("raw dr: IN FORCE (%s) for P%d (%s): raw Drive Rush action(s) %s (trigger(s) %s); %d TriggerKey(s) of it moved: %s; its specials: %s; "
             "its command grabs (allowed): %s",
             src, s + 1, sd.name.c_str(), rush.c_str(), ks.c_str(), nkeys, copies.empty() ? "none (its groups hold no special)" : copies.c_str(),
             flags_text(sd.tab.specials).c_str(), sd.tab.grabs.count() ? flags_text(sd.tab.grabs).c_str() : "none");
    }
    arm_sides();
    g_failed[0] = g_failed[1] = 0;
    return true;
}

// Each frame: the keys still on their copy, the copies still in their dictionary (a ContainsKey each). False: the game built its
// data again (given back: done again next frame)
bool verify() {
    bool keys_ok = true, copies_ok = true;
    for (const KeyRec& k : g.keys) if (!alive(k.key) || *k.field != k.now) keys_ok = false;
    for (const GroupRec& gr : g.groups) if (!alive(gr.dict.d) || !has(gr.dict, gr.id)) copies_ok = false;
    g.keys_held = g.keys_held && keys_ok;
    g.copies_held = g.copies_held && copies_ok;
    if (keys_ok && copies_ok) return true;
    give_back(strf("the game's data changed under us: keys %s, copies %s", keys_ok ? "as written" : "NOT as written", copies_ok ? "there" : "GONE"));
    return false;
}

// Each frame in force (the log only): each fighter's action; a raw Drive Rush seen ending is told and counted, then the action it
// went to (the follow-up) watched while it runs: a special out of it is told, a failure when the follow-up's frame was still in its
// kara window (read after the game's frame: a special the input check refused never shows here)
void observe() {
    for (int s = 0; s < 2; ++s) {
        Side& sd = g.side[s];
        const int id = action_id(reinterpret_cast<Obj*>(sd.pl));
        const bool rush = id >= 0 && std::find(sd.tab.rush.begin(), sd.tab.rush.end(), id) != sd.tab.rush.end();
        if (rush) {
            if (!sd.in_rush) { sd.in_rush = true; sd.rush_action = id; sd.rush_seen = 0; }
            ++sd.rush_seen;
            sd.follow = Follow{};
            continue;
        }
        int bid = -1, pre = -1, frame = -1;
        const bool read = H.ok && read_action(sd.pl, bid, pre, frame) && bid == id;
        const Arm* arm = g_arm[s].load();
        if (sd.in_rush) {
            sd.in_rush = false;
            const int t = id >= 0 ? trigger_of(sd.trg, id) : -1;
            const bool sp = t >= 0 && is_blocked(sd.trg[static_cast<size_t>(t)].cat);     // (a command grab: allowed)
            sd.tally.add(Exit{ id, sp });
            if (!sp && id >= 0) sd.follow = Follow{ id, read ? frame : -1, 1 };
            const Window* w = arm ? window_of(arm->win, id) : nullptr;
            logf("raw dr: P%d (%s) raw Drive Rush %d -> %d after %d frame(s) seen (%s)%s%s", s + 1, sd.name.c_str(), sd.rush_action, id, sd.rush_seen,
                 t >= 0 ? strf("trigger %d starts it: %s", t, kind_of(sd.trg[static_cast<size_t>(t)].cat, sd.trg[static_cast<size_t>(t)].function)).c_str()
                        : "no trigger starts it: a branch or a reaction",
                 sp ? "" : w ? strf(", its kara window frames 0..%d refused", w->end).c_str() : ", no kara window",
                 sp ? ": A SPECIAL CAME OUT OF A RAW DRIVE RUSH" : "");
            continue;
        }
        if (!sd.follow.on()) continue;
        if (id == sd.follow.action) {
            sd.follow.frame = read ? frame : -1;
            if (++sd.follow.seen > kFollowWatch) sd.follow = Follow{};
            continue;
        }
        const Follow fo = sd.follow;                  // the follow-up ended: into a special started out of it?
        sd.follow = Follow{};
        const int t = id >= 0 ? trigger_of(sd.trg, id) : -1;
        if (t < 0 || !is_blocked(sd.trg[static_cast<size_t>(t)].cat) || (read && pre != fo.action)) continue;   // (a command grab: allowed)
        const Window* w = arm ? window_of(arm->win, fo.action) : nullptr;
        const int at = fo.frame >= 0 ? fo.frame : fo.seen - 1;   // the follow-up's frame as last read (else the frames it was seen)
        const bool kara = in_kara(w, at);
        sd.tally.add_follow(kara, fo.seen);
        logf("raw dr: P%d (%s) follow-up %d -> %d after %d frame(s) seen, its frame %d (trigger %d: %s)%s", s + 1, sd.name.c_str(), fo.action, id,
             fo.seen, at, t, kind_of(sd.trg[static_cast<size_t>(t)].cat, sd.trg[static_cast<size_t>(t)].function),
             kara ? ": A SPECIAL CAME OUT OF THE FOLLOW-UP'S KARA WINDOW" : w ? strf(": after its kara window (frames 0..%d): the game's own", w->end).c_str()
                  : ": it has no kara window: the game's own");
    }
}

// Each frame in force: the circuit breaker (more refused calls in 60 frames than a real fight can make: the input check off)
void breaker() {
    if (++g_burst_frames < 60) return;
    g_burst_frames = 0;
    const int n = g_burst.exchange(0);
    if (n <= kBurstMax || g_hook_off.load()) return;
    g_hook_off.store(true);
    logf("raw dr: the input check OFF until the game restarts: %d refusals in 60 frames (%d at most expected): something is not as read", n, kBurstMax);
}

}  // namespace

void set_row(int v) {
    v = sanitize(v);
    const int was = g_row.exchange(v);
    if (was == v || (was < 0 && v == 0)) return;
    logf("raw dr: Parry Drive Rush Specials %s", v ? "Blocked" : "Game (the game's own)");
}
int row() {
    int v = g_row.load(std::memory_order_relaxed);
    if (v < 0) {
        v = sanitize(costumes::raw_dr());
        g_row.store(v);
        if (v) logf("raw dr: Parry Drive Rush Specials Blocked (settings.json)");
    }
    return v;
}
bool active() { return g.on || !g.keys.empty() || !g.groups.empty(); }

void update(int want, const char* src, uintptr_t pl0, uintptr_t pl1, bool keep) {
    if (g_off) return;
    try {
        // an online battle in force stays so until it ends (its room's value cannot change mid-battle; a frame where the room is not
        // read must never make one PC's data differ from the other's)
        std::string held;
        if (!want && keep && g.on && pl0 && pl1 && g.side[0].pl == pl0 && g.side[1].pl == pl1) {
            held = g.src;
            want = 1;
            src = held.c_str();
        }
        if (!want || !pl0 || !pl1) {
            if (active()) give_back(src ? src : "not wanted");
            g_failed[0] = g_failed[1] = 0;
            return;
        }
        if (!types()) { off(T.why.c_str()); return; }
        if (g.on) {
            // other fighters, or theirs built again (a new character in Training): back, then done again for the new ones
            const bool same = g.side[0].pl == pl0 && g.side[1].pl == pl1 && resource_raw(0) == g.side[0].res && resource_raw(1) == g.side[1].res &&
                              dict_raw(g.side[0].res) == g.side[0].dict && dict_raw(g.side[1].res) == g.side[1].dict;
            if (!same) give_back("other fighters, or their data built again");
            else {
                if (g.src != src) {
                    logf("raw dr: still in force, now from %s (was %s)", src, g.src.c_str());
                    g.src = src;
                }
                if (!verify()) return;
                breaker();
                observe();
                return;
            }
        }
        if (g_failed[0] == pl0 && g_failed[1] == pl1) return;    // (said once for these fighters)
        patch(pl0, pl1, src);
    } catch (...) {
        off("an exception while reading or writing the fighters' data");
    }
}

void install_hooks() {
    try { install_check(); } catch (...) { logf("raw dr: the input check off: an exception while its hook was installed"); }
}

void off(const char* why) {
    if (g_off) return;
    try { give_back(why ? why : "off"); } catch (...) {}
    g_off = true;
    logf("raw dr: OFF until the game restarts: %s", why ? why : "?");
}

}  // namespace slots::rawdr
