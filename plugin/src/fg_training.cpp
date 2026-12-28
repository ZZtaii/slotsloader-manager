// SF6 Slots -- a Training shortcut on the Fighting Ground list (Wael 19/12).
//
// What the game does (analysis of the game's code): the main menu's shortcut (ModeSelectMain.updateTransitionToTrainingWithMatching)
//   1. sets app.training.TrainingManager.IsTransitionByShortcut = true (set_IsTransitionByShortcut),
//   2. calls the static app.helper.flow.requestTransition(0 ESPORTS, 4 eESportsMainMenu, false, true, false, 0, null).
// The game then reloads the Fighting Ground scene; bESportsMainMenuFlow.sceneActiveWait reads the flag, puts it back to 0 and starts
// Training with the last setting. Nothing else is done here (no SoundManager.setFlowState).
//
// What this does, from the plugin's frame (never from a UIFlow state's OnUpdate): while the list's own Main state runs (its
// OnUpdate hooked, R18-checked, seen in the last frames: the list is up and takes its keys; a box, Battle Settings or a sub-screen
// over it moves the list to another state) and does not wait (Main.IsWait false), no flow is transitioning, the TrainingManager exists,
// ModeSelectMain.CanShortcutTraining() is true (the main menu's own filter: DLC, tutorial done) and none of our boxes is open: the
// guide bar shows the Training entry (core guide_entry, id 8, the menus' Y = Digital id 295) and the rising edge of Y / T opens the
// game's Yes / No box, Yes preselected as the main menu's own. Yes: the two steps above, once. A flag left at 1 while the list stays on top for 2 s is cleared.
// The key is read by music_volume.cpp's reading (musicvol::menus_y_held), the one copy.
#include "slots.hpp"
#include "slots_ui.hpp"
#include "fg_training.hpp"
#include "music_volume.hpp"
#include "options_page.hpp"
#include "words.hpp"
#include "codecheck_rt.hpp"

#include <atomic>

#include <string>

namespace slots::fgtraining {
namespace {

constexpr int32_t kGuideId = 8;               // our entries on the guide bar: music_volume.cpp 0 and 1, voice_choice.cpp 7
constexpr int kKeyYMenus = 295;               // app.InputAssign.Digital.Id UIOpenCharaBgmSelectSetting
constexpr uint32_t kStuckFrames = 120;        // the list on top this long (2 s at 60 fps) with the flag still set: cleared
constexpr uint32_t kMainGone = 2;             // frames without Main.OnUpdate: the list is not in its Main state
constexpr const char* kCodecheckCache = "reframework/data/SF6_CostumeSlots_data/codecheck_fgtraining.txt";

optpage::GameBox g_box;
bool g_was_y = false;                         // the key was held last frame
uint32_t g_top_frames = 0;                    // consecutive frames the list has been in its Main state
bool g_can_failed_said = false;
const char* g_block = "";                    // why the shortcut is off now, logged at each change (no silent exit)
bool block(const char* why) {
    if (std::string(why) != g_block) { g_block = why; logf("fg training: %s", *why ? why : "shortcut available"); }
    return true;
}

void say_once(bool& flag, const char* what) {
    if (flag) return;
    flag = true;
    logf("fg training: %s", what);
}

Obj* training_manager() {
    if (Obj* t = api().get_managed_singleton("app.training.TrainingManager")) return t;
    TD* td = api().tdb()->find_type("app.training.TrainingManager");
    Method* m = td ? method_of(td, "get_Instance", 0) : nullptr;
    return m ? call_obj(m, nullptr) : nullptr;
}

// The list's Main state: its OnUpdate seen (the frame, the state object). Our own frame count (frame() below).
std::atomic<uint32_t> g_tick{ 0 }, g_main_seen{ 0 };
std::atomic<uintptr_t> g_main_obj{ 0 };
std::atomic<bool> g_main_any{ false };
int pre_main_update(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (argc >= 2) g_main_obj.store(reinterpret_cast<uintptr_t>(argv[1]), std::memory_order_relaxed);
    g_main_seen.store(g_tick.load(std::memory_order_relaxed), std::memory_order_relaxed);
    g_main_any.store(true, std::memory_order_release);
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
codecheck::Batch g_check;
bool g_check_started = false, g_hooks_done = false, g_hooked = false;
void hooks_step() {
    if (!g_check_started) {
        g_check_started = true;
        TD* t = api().tdb()->find_type("app.menu.UIFlowFGMainMenuList.Main");
        g_check.add(t ? method_of(t, "OnUpdate", 0) : nullptr, "app.menu.UIFlowFGMainMenuList.Main.OnUpdate()");
        g_check.start(kCodecheckCache, "fg training");
        return;
    }
    if (g_hooks_done || !g_check.done()) return;
    g_hooks_done = true;
    g_check.log_summary();
    Method* m = g_check.method(0);
    const auto& e = g_check.entry(0);
    if (g_check.failed() || !m) { logf("fg training: hook %s: not found or not checked: no shortcut", e.label.c_str()); return; }
    if (!g_check.unique(0)) {
        logf("fg training: hook %s: REFUSED (R18): %d other method(s) enter its code, e.g. %s: no shortcut", e.label.c_str(), e.shared, g_check.other_label(0).c_str());
        return;
    }
    g_hooked = m->add_hook(pre_main_update, hook_post_pass, false) != 0;
    logf("fg training: hook %s: %s", e.label.c_str(), g_hooked ? "installed (its own code)" : "add_hook refused: no shortcut");
}
// The Main state ran in the last frames: its object (nullptr: not in Main)
Obj* main_state() {
    if (!g_hooked || !g_main_any.load(std::memory_order_acquire)) return nullptr;
    if (g_tick.load(std::memory_order_relaxed) - g_main_seen.load(std::memory_order_relaxed) > kMainGone) return nullptr;
    return reinterpret_cast<Obj*>(g_main_obj.load(std::memory_order_relaxed));
}

// ModeSelectMain.CanShortcutTraining(): never reads `this`, called with this = nullptr; an exception = false (said once)
bool can_shortcut() {
    TD* td = api().tdb()->find_type("app.menu.ModeSelectMain");
    Method* m = td ? method_of(td, "CanShortcutTraining", 0) : nullptr;
    if (!m) { say_once(g_can_failed_said, "ModeSelectMain.CanShortcutTraining not found: no shortcut"); return false; }
    const Ret r = call(m, nullptr);
    if (r.exception_thrown) { say_once(g_can_failed_said, "ModeSelectMain.CanShortcutTraining threw: no shortcut"); return false; }
    return (r.byte & 1) != 0;
}

bool transitioning(bool* ok) {
    Obj* bf = api().get_managed_singleton("app.bFlowManager");
    if (!bf) { if (ok) *ok = false; return true; }
    return call_bool(bf, "get_IsTransitioning", {}, ok);
}

// The two steps of the main menu's shortcut
void start_training() {
    bool ok = false;
    if (transitioning(&ok) || !ok) { logf("fg training: Yes, but a flow is transitioning (or unreadable): nothing done"); return; }
    Obj* tm = training_manager();
    if (!tm) { logf("fg training: Yes, but the TrainingManager is gone: nothing done"); return; }
    Method* setf = method_of(tm->get_type_definition(), "set_IsTransitionByShortcut", 1);
    TD* ft = api().tdb()->find_type("app.helper.flow");
    Method* req = ft ? method_of(ft, "requestTransition", 7) : nullptr;
    if (!setf) { logf("fg training: set_IsTransitionByShortcut not found: nothing done"); return; }
    if (!req) { logf("fg training: app.helper.flow.requestTransition(7 args) not found: nothing done"); return; }
    const Ret a = call(setf, tm, { arg_bool(true) });
    if (a.exception_thrown) { logf("fg training: set_IsTransitionByShortcut(true) threw: nothing done"); return; }
    logf("fg training: step 1: IsTransitionByShortcut = true");
    const Ret b = call(req, nullptr, { arg_i32(0), arg_i32(4), arg_bool(false), arg_bool(true), arg_bool(false), arg_i32(0), arg_obj(nullptr) });
    if (b.exception_thrown) {
        logf("fg training: requestTransition threw: the flag is put back");
        call(setf, tm, { arg_bool(false) });
        return;
    }
    logf("fg training: step 2: requestTransition(0, 4, false, true, false, 0, null) called");
}

// The list stays on top 2 s with the flag still set: put it back (the game would start Training at the next entry into the list)
void guard(uint32_t top_frames) {
    if (top_frames < kStuckFrames || (top_frames - kStuckFrames) % 600 != 0) return;   // read once, then every 10 s
    Obj* tm = training_manager();
    if (!tm) return;
    bool ok = false;
    const bool flag = call_bool(tm, "get_IsTransitionByShortcut", {}, &ok);
    if (ok && flag) {
        call(tm, "set_IsTransitionByShortcut", { arg_bool(false) });
        logf("fg training: shortcut flag left at 1: cleared");
    }
}

void frame_inner() {
    // the box in flight: its answer
    if (g_box.is_open()) {
        const int a = g_box.poll();
        if (a == -1) return;
        if (a == 1) { logf("fg training: box answered Yes"); start_training(); }
        else logf("fg training: box answered No (or lost)");
        g_was_y = true;                              // the key may still be down: no second box from it
        return;
    }
    Obj* main = main_state();
    if (!main) { if (g_top_frames) logf("fg training: the list left its Main state"); g_top_frames = 0; g_was_y = false; g_block = "left"; return; }
    if (!g_top_frames) logf("fg training: the list is in its Main state");
    ++g_top_frames;
    guard(g_top_frames);
    bool waits_ok = false;
    if (call_bool(main, "IsWait", {}, &waits_ok) && waits_ok) { g_was_y = false; block("off: the list waits (Main.IsWait)"); return; }

    bool ok = false;
    if (transitioning(&ok) || !ok) { g_was_y = false; block("off: a flow is transitioning (or unreadable)"); return; }
    if (!training_manager()) { block("off: no TrainingManager"); return; }
    if (!can_shortcut()) { block("off: CanShortcutTraining is false"); return; }
    if (optpage::GameBox::open_count() > 0) { block("off: a box of ours is open"); return; }
    block("");

    const SF6CoreAPI* a = ui::core();
    SF6CoreClient* c = ui::client();
    static bool said_core = false;
    if (!a || !c || !SF6CORE_HAS(a, guide_entry)) { say_once(said_core, "the Native Core has no guide_entry: no Training entry in the guide bar, the key does nothing"); return; }
    const SF6CoreStatus st = a->guide_entry(c, kGuideId, kKeyYMenus, words::game(words::G::FgTrainingGuide).c_str());
    static bool said_refused = false;
    if (st != SF6CORE_OK && !said_refused) { said_refused = true; logf("fg training: the guide bar entry refused by the core (%d)", static_cast<int>(st)); }

    const bool y = musicvol::menus_y_held();
    const bool edge = y && !g_was_y;
    g_was_y = y;
    if (!edge) return;
    if (g_box.open(words::game(words::G::FgTrainingBoxText), words::game(words::G::FgTrainingBoxTitle), 0)) logf("fg training: Y pressed on the Fighting Ground list: box opened");
    else logf("fg training: Y pressed, but the box could not be opened");
}

}  // namespace

void frame() {
    try {
        g_tick.fetch_add(1, std::memory_order_relaxed);
        hooks_step();
        frame_inner();
    } catch (...) {
        static uint32_t n = 0;
        if (n++ < 5) logf("fg training: EXCEPTION in a frame (%u)", n);
    }
}

}  // namespace slots::fgtraining
