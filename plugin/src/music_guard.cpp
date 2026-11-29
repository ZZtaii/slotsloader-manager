// SF6 Slots — added music (reframework\music_mods, the stage loader's music_slots.cpp): only the game's own track numbers leave
// the PC.
//
// The player's music settings are sent to Capcom's server by app.network.api.HatoClientAPI.Api.Outlog (read in the type database,
// 28/11), each with its request object as the first argument:
//   PostSettingBgm(PostOutlogSettingBgmIn)                   music_id: List<Int64> (the Music Player's playlist)
//   PostCharacterBgmSetting(PostOutlogCharacterBgmSettingIn) bgm_settings: List<CommonOutlogBgmSettings>, each bgm_list:
//                                                             List<CommonOutlogBgmList>, each bgm_id: Int64 (Character BGM)
//   PostGetBgmSet(PostOutlogGetBgmSetIn)                     bgm_id: Int64
// Pre-hook of each: every number of ours in the request (7 SSSS NNN with a series of 900 or more: the added music's range) is
// replaced by the game's main theme (70012001) before it is sent. The game's own state (the save, the playlist) is never touched:
// only the request object, made for that one send.
//
// OFF (kOn): never run in game yet. To turn on after one check: build with kOn = true, add a track as Character BGM and to a Music
// Player playlist, and look in SF6_CostumeSlotsNative.log for "music guard: ... replaced" on those screens' send (the hooks are
// hooked after the R18 code check, as every hook of this plugin).
// Not covered (needs a game probe, see the added-music report): whether a match sends a player's Character BGM to the opponent
// (Battle BGM "Opponent"). Watch with the guard's diag: app.network.* types holding a BgmId while an online match loads.
#include "slots.hpp"
#include "codecheck_rt.hpp"
#include "music_guard.hpp"

#include <atomic>
#include <cstring>

namespace slots::musicguard {
namespace {

constexpr bool kOn = false;                          // see the top comment
constexpr int64_t kGameTrack = 70012001;             // what is sent in place of an added track (SF6's main theme)
constexpr const char* kCodecheckCache = "reframework/data/SF6_CostumeSlots_data/codecheck_musicguard.txt";

// An added track's number: ManageId 7 SSSS NNN, series 900 to 9999 (the game's go up to 34)
bool ours(int64_t id) { return id / 10000000 == 7 && (id / 1000) % 10000 >= 900; }

enum Hook : size_t { kSetting, kChara, kGetSet, kHooks };
codecheck::Batch g_check;
bool g_check_started = false, g_hooks_done = false;
std::atomic<bool> g_hooked[kHooks] = {};
std::atomic<int> g_replaced{ 0 };

// A List<Int64>: each of ours set to the game's track
int fix_i64_list(Obj* list) {
    int n = 0;
    for (int i = 0, c = list_count(list); i < c; ++i) {
        auto r = call(list, "get_Item", { arg_i32(i) });
        if (r.exception_thrown) return n;
        int64_t v;
        memcpy(&v, r.bytes.data(), sizeof v);
        if (!ours(v)) continue;
        auto w = call(list, "set_Item", { arg_i32(i), reinterpret_cast<void*>(static_cast<uintptr_t>(kGameTrack)) });
        if (!w.exception_thrown) ++n;
    }
    return n;
}
// An object's Int64 field
int fix_i64_field(Obj* o, const char* name) {
    void* p = o ? field_ptr(o, name) : nullptr;
    if (!p) return 0;
    int64_t v;
    memcpy(&v, p, sizeof v);
    if (!ours(v)) return 0;
    memcpy(p, &kGameTrack, sizeof kGameTrack);
    return 1;
}

int pre_setting(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    try {
        Obj* in = argc >= 3 ? reinterpret_cast<Obj*>(argv[2]) : nullptr;
        if (alive(in)) {
            const int n = fix_i64_list(get_obj(in, "music_id"));
            if (n) { g_replaced += n; logf("music guard: PostSettingBgm: %d added track(s) replaced by %lld", n, (long long)kGameTrack); }
        }
    } catch (...) { logf("music guard: EXCEPTION in PostSettingBgm"); }
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
int pre_chara(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    try {
        Obj* in = argc >= 3 ? reinterpret_cast<Obj*>(argv[2]) : nullptr;
        if (alive(in)) {
            int n = 0;
            Obj* settings = get_obj(in, "bgm_settings");
            for (int i = 0, c = list_count(settings); i < c; ++i) {
                Obj* s = list_item(settings, i);
                Obj* bl = s ? get_obj(s, "bgm_list") : nullptr;
                for (int k = 0, m = list_count(bl); k < m; ++k) n += fix_i64_field(list_item(bl, k), "bgm_id");
            }
            if (n) { g_replaced += n; logf("music guard: PostCharacterBgmSetting: %d added track(s) replaced by %lld", n, (long long)kGameTrack); }
        }
    } catch (...) { logf("music guard: EXCEPTION in PostCharacterBgmSetting"); }
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
int pre_get_set(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    try {
        Obj* in = argc >= 3 ? reinterpret_cast<Obj*>(argv[2]) : nullptr;
        if (alive(in) && fix_i64_field(in, "bgm_id")) { ++g_replaced; logf("music guard: PostGetBgmSet: an added track replaced by %lld", (long long)kGameTrack); }
    } catch (...) { logf("music guard: EXCEPTION in PostGetBgmSet"); }
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}

void start_check() {
    TD* t = api().tdb()->find_type("app.network.api.HatoClientAPI.Api.Outlog");
    auto add = [&](const char* sig, const char* label) { g_check.add(t ? method_of(t, sig, 3) : nullptr, label); };
    add("PostSettingBgm", "Outlog.PostSettingBgm(PostOutlogSettingBgmIn, ...)");
    add("PostCharacterBgmSetting", "Outlog.PostCharacterBgmSetting(PostOutlogCharacterBgmSettingIn, ...)");
    add("PostGetBgmSet", "Outlog.PostGetBgmSet(PostOutlogGetBgmSetIn, ...)");
    g_check.start(kCodecheckCache, "music guard");
    g_check_started = true;
}

void install_hooks() {
    g_hooks_done = true;
    g_check.log_summary();
    if (g_check.failed()) return;
    struct H { Hook id; REFPreHookFn pre; };
    const H hooks[] = { { kSetting, pre_setting }, { kChara, pre_chara }, { kGetSet, pre_get_set } };
    for (const H& h : hooks) {
        const auto& e = g_check.entry(h.id);
        Method* m = g_check.method(h.id);
        if (!m) { logf("hook %s: not found (game update?)", e.label.c_str()); continue; }
        if (!g_check.unique(h.id)) {
            logf("hook %s: REFUSED (R18): %d other method(s) enter its code, e.g. %s", e.label.c_str(), e.shared, g_check.other_label(h.id).c_str());
            continue;
        }
        g_hooked[h.id].store(m->add_hook(h.pre, hook_post_pass, false) != 0);
        logf("hook %s: %s", e.label.c_str(), g_hooked[h.id].load() ? "hooked" : "not hooked");
    }
}

}  // namespace

void frame() {
    if constexpr (kOn) {
        if (g_hooks_done) return;
        try {
            if (!g_check_started) start_check();
            if (g_check.done()) install_hooks();
        } catch (...) { g_hooks_done = true; logf("music guard: EXCEPTION at the hooks' check: no hook"); }
    }
}

bool is_added_track(int64_t id) { return ours(id); }

}  // namespace slots::musicguard
