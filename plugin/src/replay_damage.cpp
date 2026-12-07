// SF6 Slots — native plugin: Replays > Settings' Character Damage row, in the replay (the game's rule and ours: replay_damage.hpp).
//
// Off (the default): nothing here runs but a flag read by three hooks. On:
//   - app.battle.ReplayFlowMap.setupDesc (post, replay_outfits.cpp): the replay's description is set up, offline: armed (a flag);
//   - app.PlayerBehavior.SetupAppearance (pre / post): a fighter built while armed: its address kept, an event. Nothing else in
//     the hook (it may run on any thread; the plugin's rule);
//   - LateUpdateBehavior (game thread, EV_REPLAY_DAMAGE): each fighter kept, still alive, whose battle damage field the game left
//     empty, while gBattle.Config's _GameMode is REPLAY (the game's own IsDamageExp() false for it, as read), whatever
//     gBattle.Setting.IsOnline says (a replay of an online match keeps it: replay_damage.hpp): the game's own three steps, done as SetupAppearance does them in the modes it has them
//     (new PBDamageExpression, its .ctor; stored in the fighter's field; Initialize(fighter, _PlayerID)). From then on the game
//     runs it: PlayerBehavior's update calls its Update, which finds the materials on its first call; FBattleMediator.Reset and
//     StageInit reset the damage (ResetDamageExpression); the fighter's onDestroy and the next SetupAppearance (which sets the
//     field to null outside its modes) let it go;
//   - app.esports.PBDamageExpression.Update (pre / post), the row decides alone (Wael 30/11): the damage grows only while
//     Options' Character Damage is On, a byte Update reads itself at every frame (OptionManager.<ValueProperty>.
//     <IsDamageExpressionOn>, +0x50 / +0x11: the game's cache of the option, never the saved value: OptionValueData). For one of
//     OUR components, armed, the battle's mode REPLAY: that byte reads 1 for the length of that call and gets its value back in
//     the post (a count, under a spin lock: the two fighters' updates may run side by side). Any other call (every Versus,
//     Arcade, Training, online battle, a replay with the row Off): one flag read, nothing written. The post also reads the
//     thread's pending exception (the game's own check after each call: context +0x50, then +0x18): one appearing in our call
//     is counted and said once, the replay disarmed and our components taken off at the next LateUpdateBehavior.
//   - app.battle.ReplayFlowMap.onEnd and app.battle.FGReplayFlowMap.onEnd (post): the replay's flow is over: disarmed, so no
//     model built afterwards (the Replays menu's previews) is ever touched, and the byte is back whatever happened.
// The offsets read in the game's code (SetupAppearance and Update, 30/11) are checked once against the type database: the
// component's field +0x250, the player index +0x1D0 (_PlayerID), the battle's mode +0x18 (FBattleConfig._GameMode), the option's
// cache +0x50 / +0x11. Any other: off, said once. The hot path reads raw memory at those offsets only: no call, no allocation.
//
// Options' "Character Damage Online" row (nsfw_option.cpp, settings.json "online_damage"; Wael 02/12), the same steps in live
// online battles: with the row On, SetupAppearance's fighters are kept as above; at LateUpdateBehavior a fighter of a battle
// whose gBattle.Setting.IsOnline is true and whose mode is not REPLAY gets the game's component (online_decide), one of ours;
// its Update reads the option's byte as the row says (damage_byte: 1 On, 0 Off), the game's own value back after the call.
// Our list keeps the components of fighters still holding them (the others dropped before each make: a set's games rebuild the
// fighters). The game's damage code throwing in an online battle: our components off, the online row off until the game
// restarts (said once). Nothing here runs in a battle with the row Off but a flag read in SetupAppearance and Update.
#include "slots.hpp"
#include "replay_damage.hpp"

#include <algorithm>
#include <mutex>

namespace slots::replay {
namespace {

constexpr uint32_t kFieldDamage = 0x250;            // PlayerBehavior's PBDamageExpression (SetupAppearance, 0x143862D83)
constexpr uint32_t kFieldPlayer = 0x1D0;            // the index it hands to Initialize (0x143862E00)
constexpr uint32_t kFieldMode = 0x18;               // FBattleConfig._GameMode (IsDamageExp, 0x141872714)
constexpr uint32_t kFieldValueProp = 0x50;          // OptionManager.<ValueProperty> (Update, 0x1451AC73F)
constexpr uint32_t kFieldDamageOn = 0x11;           // OptionValueProperty.<IsDamageExpressionOn> (Update, 0x1451AC74C)
constexpr uintptr_t kCtxExcHolder = 0x50, kCtxExc = 0x18;   // the thread context's pending exception (every method's check)
constexpr size_t kPendingMax = 8;

std::atomic<bool> g_armed{false};
std::atomic<bool> g_online_on{false};               // Options' Character Damage Online row (damage_set_online)
std::atomic<bool> g_online_broken{false};           // the game's damage code threw in an online battle: off for the session
std::atomic<int> g_made{0};                         // components made since armed
std::mutex g_mx;                                    // g_pending, g_said
std::vector<uintptr_t> g_pending;                   // fighters built while armed (addresses, checked before use)
uint64_t g_said = 0;                                // the reasons already logged since armed (one bit per reason and side)
thread_local std::vector<Obj*> tl_pb;               // SetupAppearance's `this`, by depth

// Our components (the hot path's list): what we made since armed, and the fighter each went to
std::atomic<uintptr_t> g_ours[kDamageMakesMax];
std::atomic<uintptr_t> g_ours_pb[kDamageMakesMax];
std::atomic<uintptr_t> g_cfg_slot{0};               // gBattle.Config's static slot
std::atomic<uintptr_t> g_om{0};                     // app.OptionManager (a singleton for the game's life)
std::atomic<int> g_thrown{0};                       // pending exceptions seen after our Update calls since armed
std::atomic<bool> g_withdraw{false};                // take our components off at the next LateUpdateBehavior
// the byte's override: a count of our Update calls under way, the byte's own value kept by the first
std::atomic_flag g_spin;                            // (clear from the start: C++20)
int g_depth = 0;
uint8_t* g_flag = nullptr;
uint8_t g_saved = 0;
thread_local bool tl_over = false;
thread_local uintptr_t tl_ctx = 0, tl_exc0 = 0;

struct Spin {
    Spin() { while (g_spin.test_and_set(std::memory_order_acquire)) {} }
    ~Spin() { g_spin.clear(std::memory_order_release); }
};

struct Types {
    bool tried = false, ok = false, ids_ok = false;
    TD* pb = nullptr;
    TD* dmg = nullptr;
    API::Field* f_dmg = nullptr;                    // PlayerBehavior's field of type PBDamageExpression
    API::Field* f_pid = nullptr;                    // PlayerBehavior._PlayerID
    API::Field* gb_config = nullptr;                // gBattle.Config (app.FBattleConfig), static
    API::Field* gb_setting = nullptr;               // gBattle.Setting (app.BattleSetting), static
    Method* m_ctor = nullptr;
    Method* m_init = nullptr;                       // Initialize(app.PlayerBehavior, System.Int32)
} T;

uint32_t offset_of(TD* td, const char* name) {
    API::Field* f = td ? field_of(td, name) : nullptr;
    return f ? f->get_offset_from_base() : 0;
}

bool types() {
    if (T.tried) return T.ok;
    T.tried = true;
    auto* tdb = api().tdb();
    TD* pb = T.pb = tdb->find_type("app.PlayerBehavior");
    T.dmg = tdb->find_type("app.esports.PBDamageExpression");
    TD* gb = tdb->find_type("gBattle");
    if (!pb || !T.dmg || !gb) { logf("replay damage: a type is missing (PlayerBehavior %d, PBDamageExpression %d, gBattle %d): off", pb != nullptr, T.dmg != nullptr, gb != nullptr); return false; }
    for (TD* t = pb; t && !T.f_dmg; t = t->get_parent_type())
        for (API::Field* f : t->get_fields()) {
            TD* ft = f && !f->is_static() ? f->get_type() : nullptr;
            if (ft == T.dmg) { T.f_dmg = f; break; }
        }
    T.f_pid = field_of(pb, "_PlayerID");
    T.gb_config = gb->find_field("Config");
    T.gb_setting = gb->find_field("Setting");
    T.m_ctor = method_of(T.dmg, ".ctor", 0);
    T.m_init = method_of(T.dmg, "Initialize", 2);
    T.ok = T.f_dmg && T.f_pid && T.gb_config && T.gb_setting && T.m_ctor && T.m_init;
    const uint32_t od = T.f_dmg ? T.f_dmg->get_offset_from_base() : 0, op = T.f_pid ? T.f_pid->get_offset_from_base() : 0;
    const uint32_t om = offset_of(tdb->find_type("app.FBattleConfig"), "_GameMode");
    const uint32_t ov = offset_of(tdb->find_type("app.OptionManager"), "<ValueProperty>k__BackingField");
    const uint32_t oo = offset_of(tdb->find_type("app.OptionManager.OptionValueProperty"), "<IsDamageExpressionOn>k__BackingField");
    T.ids_ok = T.ok && od == kFieldDamage && op == kFieldPlayer && om == kFieldMode && ov == kFieldValueProp && oo == kFieldDamageOn;
    if (T.ok) g_cfg_slot.store(reinterpret_cast<uintptr_t>(T.gb_config->get_data_raw(nullptr, false)));
    logf("replay damage: PlayerBehavior.%s +0x%X (the code: +0x%X), _PlayerID +0x%X (+0x%X), FBattleConfig._GameMode +0x%X (+0x%X), "
         "OptionManager.ValueProperty +0x%X (+0x%X), IsDamageExpressionOn +0x%X (+0x%X), gBattle Config %d Setting %d, .ctor %d, "
         "Initialize %d: %s", T.f_dmg ? T.f_dmg->get_name() : "(no PBDamageExpression field)", od, kFieldDamage, op, kFieldPlayer,
         om, kFieldMode, ov, kFieldValueProp, oo, kFieldDamageOn, T.gb_config != nullptr, T.gb_setting != nullptr,
         T.m_ctor != nullptr, T.m_init != nullptr,
         !T.ok ? "off" : T.ids_ok ? "as read in the game's code" : "NOT where the game's code reads them: off (a game update?)");
    return T.ok;
}

// once per armed replay, reason and side (P1, P2, any other): each fighter's word is told (30/11: P2's was hidden by P1's)
void say(DamageWhy w, const std::string& line, int pid = -1) {
    {
        std::lock_guard lk(g_mx);
        const int side = pid == 0 ? 0 : pid == 1 ? 1 : 2;
        const uint64_t bit = 1ull << (static_cast<int>(w) * 3 + side);
        if (g_said & bit) return;
        g_said |= bit;
    }
    logf("replay damage: %s", line.c_str());
}

Obj* static_obj(API::Field* f) {                   // (custom_combos' and the Color Mod's way to a gBattle static)
    void* raw = f ? f->get_data_raw(nullptr, false) : nullptr;
    return raw ? *static_cast<Obj**>(raw) : nullptr;
}

// ---- the hot path's reads: raw memory at the offsets checked in types() ----
int battle_mode_raw() {
    const uintptr_t slot = g_cfg_slot.load(std::memory_order_relaxed);
    const uint8_t* cfg = slot ? *reinterpret_cast<uint8_t* const*>(slot) : nullptr;
    return cfg ? *reinterpret_cast<const int32_t*>(cfg + kFieldMode) : -1;
}
uint8_t* option_byte_raw() {
    const uintptr_t om = g_om.load(std::memory_order_relaxed);
    uint8_t* vp = om ? *reinterpret_cast<uint8_t**>(om + kFieldValueProp) : nullptr;
    return vp ? vp + kFieldDamageOn : nullptr;
}
uintptr_t pending_exception(uintptr_t ctx) {
    const uintptr_t holder = ctx ? *reinterpret_cast<const uintptr_t*>(ctx + kCtxExcHolder) : 0;
    return holder ? *reinterpret_cast<const uintptr_t*>(holder + kCtxExc) : 0;
}
bool ours(uintptr_t c) {
    for (const auto& o : g_ours) if (o.load(std::memory_order_relaxed) == c) return c != 0;
    return false;
}
void forget_ours() {
    for (size_t i = 0; i < kDamageMakesMax; ++i) { g_ours[i].store(0); g_ours_pb[i].store(0); }
}
int free_slot() {
    for (int i = 0; i < kDamageMakesMax; ++i) if (!g_ours[i].load()) return i;
    return -1;
}
// (online, game thread) the entries whose fighter is gone or holds another component dropped; the number left
int prune_ours() {
    int left = 0;
    for (size_t i = 0; i < kDamageMakesMax; ++i) {
        const uintptr_t c = g_ours[i].load();
        if (!c) continue;
        Obj* pb = reinterpret_cast<Obj*>(g_ours_pb[i].load());
        bool keep = pb && alive(pb) && T.f_dmg;
        if (keep) {
            TD* td = pb->get_type_definition();
            keep = td && (td == T.pb || td->is_derived_from(T.pb));
        }
        if (keep) {
            void* slot = T.f_dmg->get_data_raw(pb, false);
            keep = slot && *static_cast<uintptr_t*>(slot) == c;
        }
        if (keep) ++left;
        else { g_ours[i].store(0); g_ours_pb[i].store(0); }
    }
    return left;
}
bool online_wanted() { return g_online_on.load(std::memory_order_relaxed) && !g_online_broken.load(std::memory_order_relaxed); }
// the byte back (a disarm on the game thread, no Update of ours under way any more): its value kept by the first override
void byte_back(const char* why) {
    Spin s;
    if (g_depth != 0 && g_flag) {
        *g_flag = g_saved;
        logf("replay damage: Options' Character Damage given back its value (%s, %d call(s) of ours had not ended)", why, g_depth);
    }
    g_depth = 0;
}

// The flow map the game runs now (bFlowManager -> m_flow_work -> _FlowMap), by its type's name: told when an online
// battle's damage is made, so a model built outside a battle (a menu's preview) would show in the log
std::string flow_map_name() {
    Obj* fm = api().get_managed_singleton("app.bFlowManager");
    Obj* fw = fm ? get_obj(fm, "m_flow_work") : nullptr;
    Obj* map = fw ? get_obj(fw, "_FlowMap") : nullptr;
    TD* td = alive(map) ? map->get_type_definition() : nullptr;
    return td ? td->get_full_name() : std::string("none");
}

// The game's own new PBDamageExpression(): allocated, then its .ctor (IsEnable on, its two material lists)
Obj* make_component() {
    Obj* c = T.dmg->create_instance(REFRAMEWORK_CREATE_INSTANCE_FLAGS_SIMPLIFY);
    if (c) {
        if (call(T.m_ctor, c).exception_thrown) return nullptr;
    } else {
        c = T.dmg->create_instance(REFRAMEWORK_CREATE_INSTANCE_FLAGS_NONE);
    }
    bool ok = false;
    if (!c || !call_bool(c, "get_IsEnable", {}, &ok) || !ok) return nullptr;   // the .ctor's mark
    return c;
}

void build(Obj* pb) {
    if (!alive(pb) || !types()) return;
    TD* td = pb->get_type_definition();
    if (!td || (td != T.pb && !td->is_derived_from(T.pb))) return;   // (the address kept is something else by now)
    void* slot = T.f_dmg->get_data_raw(pb, false);
    const bool has = slot && *static_cast<Obj**>(slot);
    Obj* config = static_obj(T.gb_config);
    Obj* setting = static_obj(T.gb_setting);
    int32_t mode = -1, pid = -1;
    bool online = true;
    if (config) get_i32(config, "_GameMode", mode);
    if (setting) get_bool(setting, "IsOnline", online);
    get_i32(pb, "_PlayerID", pid);
    if (!g_om.load()) g_om.store(reinterpret_cast<uintptr_t>(api().get_managed_singleton("app.OptionManager")));
    bool ids_ok = T.ids_ok && slot != nullptr && g_om.load() != 0;
    if (ids_ok && config && !has) {                 // the game's own test, against the one read in its code
        bool called = false;
        const bool game_says = call_bool(config, "IsDamageExp", {}, &called);
        if (called && game_says != game_damage_mode(mode)) {
            say(DamageWhy::Fields, "the game's IsDamageExp() says " + std::string(game_says ? "yes" : "no") + " for game mode " +
                std::to_string(mode) + ", its code read on 30/11 says otherwise: off (a game update?)", pid);
            ids_ok = false;
        }
    }
    // a replay's fighter: the Replays row (armed); any other battle's: the online row
    const bool replay = mode == kModeReplay;
    const int used = replay ? g_made.load() : prune_ours();
    DamageWhy w = replay ? damage_decide(true, g_armed.load(), has, mode, online, pid, ids_ok, used)
                         : online_decide(g_online_on.load(), g_online_broken.load(), has, mode, online, pid, ids_ok, used);
    if (w == DamageWhy::Make && free_slot() < 0) w = DamageWhy::Cap;
    if (w != DamageWhy::Make) {
        say(w, std::string("a fighter (P") + std::to_string(pid + 1) + ", game mode " + std::to_string(mode) + (online ? ", online flag" : "") +
               ") left as the game built it: " + damage_why_text(w), pid);
        return;
    }
    Obj* c = make_component();
    if (!c) { say(DamageWhy::Fields, "PBDamageExpression could not be made (its .ctor): no battle damage in this replay", pid); return; }
    c->add_ref();                                   // the fighter's field holds it, as the game's own store does
    *static_cast<Obj**>(slot) = c;
    const Ret r = call(T.m_init, c, { arg_obj(pb), arg_i32(pid) });
    if (r.exception_thrown) {
        *static_cast<Obj**>(slot) = nullptr;
        c->release();
        say(DamageWhy::Fields, "PBDamageExpression.Initialize threw: no battle damage in this replay", pid);
        return;
    }
    const int n = ++g_made;                         // (made since armed: the replay's cap)
    const int at = free_slot();                     // (checked free above, on this thread: the only one that fills)
    g_ours_pb[at].store(reinterpret_cast<uintptr_t>(pb));
    g_ours[at].store(reinterpret_cast<uintptr_t>(c));
    const uint8_t* b = option_byte_raw();
    if (replay)
        logf("replay damage: P%d's battle damage made (game mode %d, %s; %d in this replay; Options' Character Damage %s, the "
             "replay's row decides)", pid + 1, mode, online ? "a replay of an online match" : "a replay of an offline match", n,
             !b ? "not read" : damage_value_english(*b != 0));
    else
        logf("replay damage: P%d's battle damage made in an online battle (game mode %d, flow %s; %d of ours alive; Options' "
             "Character Damage %s, the Character Damage Online row decides)", pid + 1, mode, flow_map_name().c_str(), used + 1,
             !b ? "not read" : damage_value_english(*b != 0));
}

// Our components off their fighters (game thread): after a pending exception in their Update
void withdraw() {
    int off = 0;
    for (size_t i = 0; i < kDamageMakesMax; ++i) {
        Obj* pb = reinterpret_cast<Obj*>(g_ours_pb[i].load());
        const uintptr_t c = g_ours[i].load();
        if (!pb || !c || !alive(pb) || !T.f_dmg) continue;
        TD* td = pb->get_type_definition();
        if (!td || (td != T.pb && !td->is_derived_from(T.pb))) continue;
        void* slot = T.f_dmg->get_data_raw(pb, false);
        if (!slot || *static_cast<uintptr_t*>(slot) != c) continue;   // the game replaced it: its own now
        *static_cast<Obj**>(slot) = nullptr;
        reinterpret_cast<Obj*>(c)->release();
        ++off;
    }
    forget_ours();
    logf("replay damage: %d component(s) taken off after %d exception(s) in the game's damage code", off, g_thrown.load());
}

// ---- hooks ----
int pre_setup_appearance(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (tl_pb.size() > 16) tl_pb.clear();           // (a post never called: the stack stays small)
    tl_pb.push_back(argc >= 2 && (g_armed.load(std::memory_order_relaxed) || online_wanted()) ? reinterpret_cast<Obj*>(argv[1]) : nullptr);
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
void post_setup_appearance(void**, REFrameworkTypeDefinitionHandle, unsigned long long) {
    if (tl_pb.empty()) return;
    Obj* pb = tl_pb.back();
    tl_pb.pop_back();
    if (!pb || !(g_armed.load(std::memory_order_relaxed) || online_wanted()) || g_closing.load(std::memory_order_relaxed)) return;
    {
        std::lock_guard lk(g_mx);
        const uintptr_t a = reinterpret_cast<uintptr_t>(pb);
        if (g_pending.size() >= kPendingMax || std::find(g_pending.begin(), g_pending.end(), a) != g_pending.end()) return;
        g_pending.push_back(a);
    }
    post(EV_REPLAY_DAMAGE);
}

void disarm(const char* why) {
    if (!g_armed.exchange(false)) return;
    {
        std::lock_guard lk(g_mx);
        g_pending.clear();
    }
    logf("replay damage: disarmed (%s), %d made", why, g_made.load());
}
void post_replay_end(void**, REFrameworkTypeDefinitionHandle, unsigned long long) {
    disarm("the replay's flow ended");
    byte_back("the replay's flow ended");
}

// PBDamageExpression.Update, every frame of every fighter that has one: outside an armed replay, one flag read
int pre_update(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    tl_over = false;
    // (a flag read in any battle with both rows Off; g_online_on, not online_wanted(): a component of ours left on a fighter
    // reads Off after a throw until the fighter goes)
    if (!(g_armed.load(std::memory_order_relaxed) || g_online_on.load(std::memory_order_relaxed)) || argc < 2) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    const uintptr_t self = reinterpret_cast<uintptr_t>(argv[1]);
    const int want = damage_byte(ours(self), battle_mode_raw(), g_armed.load(std::memory_order_relaxed), online_wanted());
    if (want < 0) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    uint8_t* b = option_byte_raw();
    if (!b) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    tl_ctx = reinterpret_cast<uintptr_t>(argv[0]);
    tl_exc0 = pending_exception(tl_ctx);
    {
        Spin s;
        if (g_depth++ == 0) { g_flag = b; g_saved = *b; }
        *g_flag = static_cast<uint8_t>(want);
    }
    tl_over = true;
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
void post_update(void**, REFrameworkTypeDefinitionHandle, unsigned long long) {
    if (!tl_over) return;
    tl_over = false;
    {
        Spin s;
        if (g_depth > 0 && --g_depth == 0 && g_flag) *g_flag = g_saved;
    }
    const uintptr_t e = pending_exception(tl_ctx);
    if (e && e != tl_exc0) {
        const bool in_replay = battle_mode_raw() == kModeReplay;
        if (g_thrown.fetch_add(1) == 0)
            logf("replay damage: the game's damage code threw in this %s (a pending exception after PBDamageExpression.Update): "
                 "%s, our components taken off", in_replay ? "replay" : "online battle",
                 in_replay ? "disarmed" : "the Character Damage Online row off until the game restarts");
        if (!in_replay) g_online_broken.store(true);
        g_armed.store(false);
        g_withdraw.store(true);
        post(EV_REPLAY_DAMAGE);
    }
}

} // namespace

void damage_arm(uintptr_t map, bool on, int mode) {
    if (!on) { disarm("a replay set up with the row Off, or a live network battle"); return; }
    {
        std::lock_guard lk(g_mx);
        g_pending.clear();
        g_said = 0;
    }
    forget_ours();
    g_made.store(0);
    g_thrown.store(0);
    g_withdraw.store(false);
    g_armed.store(true);
    logf("replay damage: armed for replay %p (its description's game mode %d%s)", reinterpret_cast<void*>(map), mode,
         mode == kModeReplay ? ", REPLAY" : "");
}

bool in_replay_mode() { return battle_mode_raw() == kModeReplay; }

// Options' Character Damage Online row (nsfw_option.cpp): at start and at each change. From the next fighters built; the
// components already made read the new value at their next Update (damage_byte).
void damage_set_online(bool on) {
    if (g_online_on.exchange(on) == on) return;
    logf("replay damage: Character Damage Online %s%s", on ? "Show" : "Hide",
         g_online_broken.load() ? " (off until the game restarts: the game's damage code threw)" : "");
}

void damage_install_hooks() {
    auto* tdb = api().tdb();
    TD* pb = tdb->find_type("app.PlayerBehavior");
    TD* dmg = tdb->find_type("app.esports.PBDamageExpression");
    if (!pb || !dmg) { logf("replay damage: PlayerBehavior or PBDamageExpression missing (game update?): off"); return; }
    damage_set_online(costumes::online_damage());   // (the Options row follows at its setup)
    hook_all(pb, "SetupAppearance", pre_setup_appearance, post_setup_appearance);
    hook_all(dmg, "Update", pre_update, post_update);
    hook_all(tdb->find_type("app.battle.ReplayFlowMap"), "onEnd", nullptr, post_replay_end);
    hook_all(tdb->find_type("app.battle.FGReplayFlowMap"), "onEnd", nullptr, post_replay_end);
}

void damage_tick(uint32_t ev) {
    if (!(ev & EV_REPLAY_DAMAGE)) return;
    if (g_withdraw.exchange(false)) {
        try { withdraw(); } catch (...) { logf("replay damage: EXCEPTION while taking our components off"); }
        byte_back("the game's damage code threw");
        std::lock_guard lk(g_mx);
        g_pending.clear();
        return;
    }
    std::vector<uintptr_t> todo;
    {
        std::lock_guard lk(g_mx);
        todo.swap(g_pending);
    }
    for (uintptr_t a : todo) {
        try { build(reinterpret_cast<Obj*>(a)); } catch (...) { logf("replay damage: EXCEPTION while making a fighter's battle damage"); }
    }
}

} // namespace slots::replay
