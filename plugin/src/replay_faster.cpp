// SF6 Slots — Replays > Settings: Faster Replay (Wael 04/12). On: a replay skips its intro, its round results, its K.O. scenes and
// its win poses, so the fights follow each other at once (the 5th row, the winner's banner, is hidden by replay_tab.cpp winner_tick). A port of the hooks of the downloaded Lua script replaylabs_sf6.lua
// (its hooks only: no window, no keys, no "Prevent K.O. Skip"), all post-hooks that override the return value:
//   - app.battle.bBattleFlow.updateReplayRoundResult and .updateReplayKO -> 2;
//   - nBattle.sPlayer.IsDemoCancel -> true;
//   - app.esports.bBattleFighterEmoteFlow.setup (pre keeps `this`): when its mInputType is 3 (a replay's emote), mWaitTime = 0.0016
//     (a float field); return 2; and .playTimeline, .fadeOut, .releaseWait -> 2.
// "A replay is running": for the emote flow's four hooks the Lua's own test (the hooked object's mInputType 3: the game mode is set
// later than the first replay's intro); for the others the game mode of the battle's config is REPLAY (replay_damage.cpp reads it as raw memory: one pointer
// and one int, cheap enough for a hook that may run every frame). The Lua's own flag (an emote setup with mInputType 3) is kept
// for the emote setup's test only.
// Safety (a hooked shared stub once ran on every object): each method is looked up on its declaring type and hooked only when
// its raw function is the type's own (not a parent's, nor the other types named below); the verdicts are logged at install. A
// hook whose `this` is not of its type 1000 times does nothing more. Hooks cannot be removed (plugin API 1.10): they stay.
#include "slots.hpp"
#include "replay_faster.hpp"
#include "replay_logic.hpp"

#include <atomic>
#include <cstring>

namespace slots::replayfaster {
namespace {

constexpr int kCall = REFRAMEWORK_HOOK_CALL_ORIGINAL;
constexpr int kForeignMax = 1000;                 // calls on another type before a hook gives up
constexpr int kHookCount = 7;
constexpr int kInputTypeReplay = 3;               // bBattleFighterEmoteFlow.mInputType of a replay
constexpr float kEmoteWait = 0.0016f;

std::atomic<int> g_mask{ 0 };                    // the bits On (replay_logic.hpp kFasterIntros...)
std::atomic<bool> g_installed{ false };
std::atomic<int> g_skips{ 0 };                    // the parts skipped since the last replay's start (logged once per replay)
std::atomic<uint32_t> g_last_skip{ 0 };           // the frame of the last skip

enum RetKind { kRetInt2 = 0, kRetTrue = 1 };
struct Hook {
    const char* type_name;
    const char* method;
    RetKind ret;
    int bit;                                      // the page row that drives it
    TD* td = nullptr;                             // the hooked type; nullptr: not hooked
    bool by_ref = false;                          // a class: argv[1] is its object, tested by the breaker
    std::atomic<int> foreign{ 0 };
    std::atomic<bool> dead{ false };
};
Hook g_hooks[kHookCount] = {
    { "app.battle.bBattleFlow", "updateReplayRoundResult", kRetInt2, replay::kFasterRounds },
    { "app.battle.bBattleFlow", "updateReplayKO", kRetInt2, replay::kFasterKo },
    { "nBattle.sPlayer", "IsDemoCancel", kRetTrue, replay::kFasterDemos },
    { "app.esports.bBattleFighterEmoteFlow", "setup", kRetInt2, replay::kFasterIntros },
    { "app.esports.bBattleFighterEmoteFlow", "playTimeline", kRetInt2, replay::kFasterIntros },
    { "app.esports.bBattleFighterEmoteFlow", "fadeOut", kRetInt2, replay::kFasterIntros },
    { "app.esports.bBattleFighterEmoteFlow", "releaseWait", kRetInt2, replay::kFasterIntros },
};


thread_local bool tl_armed[kHookCount] = {};     // per hook: its pre passed (one flag each: a hooked method may call another)
thread_local Obj* tl_emote[kHookCount] = {};      // the emote flow hooks' `this` (hooks 3..6), kept by their pre

int pre_any(int argc, void** argv, Hook& h) {
    tl_armed[&h - g_hooks] = false;
    if (!(g_mask.load(std::memory_order_relaxed) & h.bit) || h.dead.load(std::memory_order_relaxed) || g_closing.load(std::memory_order_relaxed)) return kCall;
    if (h.by_ref) {
        Obj* self = argc >= 2 ? reinterpret_cast<Obj*>(argv[1]) : nullptr;
        if (!self || self->get_type_definition() != h.td) {
            if (h.foreign.fetch_add(1) + 1 == kForeignMax) {
                h.dead.store(true);
                logf("(faster replay) %s.%s: %d calls on another type, this hook does nothing more", h.type_name, h.method, kForeignMax);
            }
            return kCall;
        }
    }
    tl_armed[&h - g_hooks] = true;
    return kCall;
}
template <int N> int pre_n(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    const int rc = pre_any(argc, argv, g_hooks[N]);
    if constexpr (N >= 3) tl_emote[N] = tl_armed[N] && argc >= 2 ? reinterpret_cast<Obj*>(argv[1]) : nullptr;
    return rc;
}
void skip_counted() {
    const uint32_t last = g_last_skip.exchange(g_frame ? g_frame : 1);
    const int was = g_skips.fetch_add(1);
    if (!last || g_frame - last > 1800) {             // no skip for 30 s of frames: another replay
        g_skips.store(1);
        logf("(faster replay) on for this replay (the last one skipped %d parts)", was);
    }
}
template <int N> void post_n(void** ret_val, REFrameworkTypeDefinitionHandle, unsigned long long) {
    Hook* h = tl_armed[N] ? &g_hooks[N] : nullptr;
    tl_armed[N] = false;
    if (!h || !ret_val) return;
    if constexpr (N >= 3) {                               // the emote flow: the Lua's own test, on the hooked object: mInputType 3 (a replay's)
        Obj* self = tl_emote[N];                          // (the battle's game mode is set later than the first replay's intro)
        tl_emote[N] = nullptr;
        void* in = self ? field_ptr(self, "mInputType") : nullptr;
        if (!in || *static_cast<int32_t*>(in) != kInputTypeReplay) return;
        if constexpr (N == 3) if (void* w = field_ptr(self, "mWaitTime")) *static_cast<float*>(w) = kEmoteWait;
    } else {
        if (!replay::in_replay_mode()) return;            // the others: the battle's game mode (REPLAY)
    }
    skip_counted();
    uintptr_t v = reinterpret_cast<uintptr_t>(*ret_val);
    if (h->ret == kRetTrue) v = (v & ~static_cast<uintptr_t>(0xFF)) | 1;   // a System.Boolean: its low byte
    else v = 2;
    *ret_val = reinterpret_cast<void*>(v);
}

using PreFn = int (*)(int, void**, REFrameworkTypeDefinitionHandle*, unsigned long long);
using PostFn = void (*)(void**, REFrameworkTypeDefinitionHandle, unsigned long long);
const PreFn kPre[kHookCount] = { pre_n<0>, pre_n<1>, pre_n<2>, pre_n<3>, pre_n<4>, pre_n<5>, pre_n<6> };
const PostFn kPost[kHookCount] = { post_n<0>, post_n<1>, post_n<2>, post_n<3>, post_n<4>, post_n<5>, post_n<6> };

uintptr_t raw_of(TD* t, const char* name) {
    Method* m = t ? t->find_method(name) : nullptr;
    return m ? reinterpret_cast<uintptr_t>(m->get_function_raw()) : 0;
}
void install() {
    auto* tdb = api().tdb();
    for (int i = 0; i < kHookCount; ++i) {
        Hook& h = g_hooks[i];
        TD* td = tdb->find_type(h.type_name);
        Method* m = td ? td->find_method(h.method) : nullptr;
        if (!m || !m->get_function_raw()) { logf("(faster replay) %s.%s: %s, skipped", h.type_name, h.method, td ? "method not found" : "type not found"); continue; }
        const uintptr_t mine = reinterpret_cast<uintptr_t>(m->get_function_raw());
        TD* decl = m->get_declaring_type();
        uintptr_t clash = 0;
        const char* clash_with = "";
        for (TD* p = td->get_parent_type(); p && !clash; p = p->get_parent_type())
            if (raw_of(p, h.method) == mine) { clash = mine; clash_with = "a parent's"; }
        // the other types named in the brief: the battle flow for the emote flow's methods (and the reverse)
        if (!clash && i >= 3 && raw_of(tdb->find_type("app.battle.bBattleFlow"), h.method) == mine) { clash = mine; clash_with = "bBattleFlow's"; }
        if (!clash && i < 2 && raw_of(tdb->find_type("app.esports.bBattleFighterEmoteFlow"), h.method) == mine) { clash = mine; clash_with = "the emote flow's"; }
        const bool own = decl == td && !clash;
        logf("(faster replay) %s.%s %p, declared by %s%s%s: %s", h.type_name, h.method, reinterpret_cast<void*>(mine),
             decl ? decl->get_full_name().c_str() : "?", clash ? ", same function as " : "", clash_with,
             own ? "its own, hooked" : "SHARED, skipped");
        if (!own) continue;
        h.by_ref = !td->is_valuetype();
        h.td = td;
        if (!m->add_hook(kPre[i], kPost[i], false)) { h.td = nullptr; logf("(faster replay) %s.%s: the hook was refused", h.type_name, h.method); }
    }
}

}  // namespace

void set(int mask) {
    g_mask.store(mask);
    if (!mask || g_installed.exchange(true)) return;
    try { install(); } catch (...) { logf("(faster replay) EXCEPTION at install: the hooks done stay"); }
}

}  // namespace slots::replayfaster
