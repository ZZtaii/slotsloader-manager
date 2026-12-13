// SF6 Slots — Training's pause menu popup "P1 / P2 Character Select" (agent GenericCharacterDetailSetting_FG, flow
// app.UIFlowCharacterDetailSetting: Costume, Color, Control Type, Button Preset, Button Release Input, Stick Sensitivity):
// the fighter its Costume and Color rows show, in 3D, on the right of its window.
//
// - The model: Battle Settings' fighter capture room, borrowed as Replays > Settings does (capture_preview.cpp, owner kPopup:
//   one owner at a time, the proven wait before a new fighter / outfit, a colour recoloured in place, shown only once the room's
//   fighter is the one asked and ready). The fighter: the popup's MatchingFighterSetting (FighterId, GetCostumeId(),
//   GetColorId()), read every kReadEvery frames (the game has no event for a row's change). The Color Mod's RW / MC entries:
//   the Color row shows the entry's label (the Color Mod's own way of reading it, colour_track.cpp): that entry on colour 02,
//   asked of the Color Mod by the preview scope (colormod_link.hpp), as Replays does. The Random outfit and the Random colour:
//   Outfit 1 / colour 01, as Replays previews them. While the Color Mod's DI mode or our costume options hold the popup's rows
//   (rto::select::claim), the popup's getters answer what it had and the entry shown stays (popup_preview_logic.hpp).
// - The costume options: the room's fighter is rto's preview model while the popup shows it (rto::popup_preview: the model,
//   its passes and its files are Battle Settings' preview's): it wears the popup's side's options, this visit's pending ones
//   first (the costume options mode's rows, rto_select.cpp), a row stepped worn at once (rto::popup_preview_changed). A model
//   first shows once it wore them (rto::popup_preview_dressed), or kDressWait frames after it was ready anyway (logged).
// - The picture: the popup's GUI has no element for a render, and the plugin never creates UI: a copy (the core's
//   ui_clone_control) of the Costume row's right arrow panel (p_Spin_costume > p_MouseDecideOperable_R: its e_tex_arrow, the
//   popup's only kind of via.gui.Texture, is the picture), named c_slots_preview, added as c_main's last child. It shows the
//   room's render target (setTexture, the band around the fighter in ratio units) right of the window (popup_preview_logic.hpp),
//   only while the model shows exactly the rows' choice.
// - The camera: Fighter Settings' preview camera (rto_camera.cpp, the costume options menu's and the Color Mod editor's feel,
//   limits and input), on this room's model while its picture shows: right stick = turn, L3 + right stick = pan, R2 / L2 =
//   zoom; mouse over the picture: left drag = turn, middle drag = pan, wheel = zoom; PageUp / PageDown = zoom. It drives the
//   FighterSpinCtrl above the room's model ("Rot", mAngle) and its ess_DefaultCamera. A new outfit or fighter is a new room:
//   a fresh view (as on Fighter Settings); a colour change keeps it. Off (its position put back) when the picture goes.
//   Its hints, one line right-aligned just above the outfit's name while it is on: Fighter Settings' camera blocks' words and
//   glyphs (Move and Zoom: the game's words; the turn: ours, camera.rotate), the pad's or the mouse's as the game's guide shows
//   them; a third copy of the same value panel (c_slots_camera_hints).
// - The outfit's name: a copy of the Costume row's value text panel (p_Spin_costume > p_TextList_*: its e_text), named
//   c_slots_outfit_name, under c_main, right-aligned at the screen's bottom right on the guide bar's line, never squeezed nor
//   cut (popup_preview_logic.hpp); the name Fighter Settings shows (fsname::outfit_name), uncut.
// - The copies: R19, made inside the popup PART's own update (post-hook of app.UIPartsMatchingFighterSetting.OnUpdate; the
//   flow's Wait.OnUpdate hands back unfinished duplicates, seen 01/12); the frame only asks. R35: found again by name under
//   c_main, every write through the core. Hidden + ForceInvisible when not shown. They live and die with the popup's GUI (no
//   API removes a copy): hidden when the popup closes, used again at the next visit.
// - When: offline Training only (the battle's app.EGameMode 2, not online), from the frame the popup shows (its control main
//   ActualVisible, its flow's Param and MatchingFighterSetting alive) until it goes (Confirm, Back, the pause menu closed,
//   Training left: the room given back, the Color Mod's preview request cleared, the picture hidden). Gate: one atomic read
//   while the popup flow's update has not run for kHookWindow frames, plus one registry read every kLookEvery frames.
// - Off: settings.json "training_preview": false (read when the game starts), an older core, the hook not placed. Any failure
//   leaves no picture and one log line ("training popup: ..." in native_log.txt).
#include "popup_preview.hpp"
#include "popup_preview_logic.hpp"
#include "capture_preview.hpp"
#include "colormod_link.hpp"
#include "rto.hpp"
#include "slots_ui.hpp"
#include "words.hpp"
#include "scroll_logic.hpp"
#include "../../common/shared_stub.hpp"

#include <cstdio>
#include <optional>

namespace slots::popuppreview {
namespace {

constexpr const char* kAgent = "GenericCharacterDetailSetting_FG";
constexpr const char* kCopyName = "c_slots_preview";       // not "p_...": never taken for a UI part (R20)
constexpr const char* kCopyTex = "e_tex_arrow";            // the texture inside the copied panel: the picture
constexpr const char* kNameCopy = "c_slots_outfit_name";   // the outfit's name: a copy of the Costume row's value panel
constexpr const char* kNameText = "e_text";                // the text inside it
constexpr const char* kHintsCopy = "c_slots_camera_hints"; // the camera's hints: another copy of that panel
constexpr const char* kSettings = "reframework/data/SF6_CostumeSlots_data/settings.json";
constexpr const char* kSwitch = "training_preview";        // false: no preview (the kill switch)
constexpr int kTrainingMode = 2;                           // app.EGameMode Training
constexpr uint32_t kHookWindow = 30;                       // the popup flow's update seen this recently: the frame looks
constexpr uint32_t kLookEvery = 30;                        // else a look every 30 frames (the hook may not run: logged)
constexpr uint32_t kReadEvery = 3;                         // the popup's rows read every 3 frames
constexpr uint32_t kCopyWait = 60;                         // the copy asked and still missing a second later: no picture
constexpr uint32_t kRewrite = 20;                          // place, size and colour written again every 20 frames while shown
constexpr uint32_t kEntriesEvery = 120;                    // the Color Mod's entries of the outfit read again (its catalogue)
constexpr int kMaxRefused = 3;                             // copies refused: none asked any more this session
constexpr int kMaxFaults = 5;
constexpr int64_t kAssetTexture = 1;                       // via.gui.TextureAssetType: a texture (the arrow drew a sheet's pattern)
constexpr int64_t kUvRatio = 1;                            // via.gui.UVValueType: ratio units
constexpr uint32_t kColWhite = 0xFFFFFFFF;                 // the target's own colours (the arrow's tint off)
constexpr uint32_t kDressWait = 60;                        // a model ready but not wearing its options yet: shown anyway after this

const SF6CoreAPI* A() { return ui::core(); }
SF6CoreClient* C() { return ui::client(); }

// ---- the hook's side: the popup flow's update (any thread: numbers, and the copy the frame asked for) ----
std::atomic<uint32_t> g_hook_seen{ 0 };                    // the frame the popup flow's update last ran (0: never)
std::atomic<uintptr_t> g_copy_agent{ 0 };                  // the frame asks for the copy in this agent's popup
std::atomic<uint32_t> g_copy_asked{ 0 };
std::atomic<int> g_copy_status{ 1000 }, g_refused{ 0 };
// The texts of ours (the outfit's name, the camera's hints): each a copy of the Costume row's value panel (its e_text) under
// c_main, right-aligned on its text's right middle; the hook's side (status, refusals) and the frame's
struct TextCopy {
    const char* name;                                      // the copy's name under c_main (not "p_...": R20)
    const char* what;                                      // its words in the log
    float x, y;                                            // its text's right middle in c_main
    std::atomic<int> status{ 1000 }, refused{ 0 };
    uintptr_t styled = 0;                                  // the copy styled (address)
    std::string written;                                   // the text last written on it
    bool shown = false, logged = false, refused_logged = false;
    uint32_t drawn_at = 0, ask = 0;
};
TextCopy g_name_tc{ kNameCopy, "outfit name", kNameX, kNameY };
TextCopy g_hints_tc{ kHintsCopy, "camera hints", kHintsX, kHintsY };
TextCopy* const kTexts[] = { &g_name_tc, &g_hints_tc };
void visit_reset(TextCopy& t) { t.styled = 0; t.written.clear(); t.shown = t.logged = false; t.ask = t.drawn_at = 0; }

// ---- frame state ----
bool g_init = false, g_ok = false;
int g_faults = 0;
int64_t g_cp_center = -1;                                  // via.gui.ControlPoint.CenterCenter
int64_t g_cp_right = 6, g_pa_right = 6;                    // via.gui.ControlPoint / PageAlignment RightCenter (read by name)
bool g_up = false;                                         // a visit followed
bool g_training = false;                                   // ... in offline Training: the preview runs
Obj *g_agent = nullptr, *g_flow = nullptr;
int g_target = 1;                                          // the side the popup sets (its SettingTargetPlayerIndex + 1)
uint32_t g_read_at = 0, g_first_ask = 0, g_drawn_at = 0;
bool g_shown = false;                                      // the picture shows
uintptr_t g_dressed = 0;                                   // the copy given the render target (address)
bool g_held_logged = false, g_copy_logged = false, g_unread_logged = false, g_place_logged = false, g_main_logged = false;
bool g_rtt_logged = false, g_refused_logged = false;
bool g_dress_failed = false;                               // the copy refused the render target: not asked again this visit
Pick g_pick;
Obj* g_cam_refused = nullptr;                              // the model the camera was refused for (logged once per model)
uint32_t g_ready_at = 0;                                   // the room's model ready (showing) since, the picture not shown yet
bool g_dress_logged = false;
// the outfit's name
std::string g_name;                                        // shown
int g_name_fid = -1, g_name_cos = -1;
int g_hints_pad = -1;                                      // the hints' glyphs: 1 the pad's, 0 the mouse's (read every 10 frames)
int g_entries_fid = -1, g_entries_cos = -1;
uint32_t g_entries_at = 0;
std::vector<EntryLabel> g_entries;

void* find(void* root, const char* name, int depth) { return root ? A()->ui_find_child(root, name, depth) : nullptr; }
Obj* control_main(Obj* agent) { return alive(agent) ? call_obj(agent, "get_ControlMain") : nullptr; }
// The popup's c_main: the agent's main control itself, or the panel of that name under it
void* main_panel(Obj* cm) {
    if (!cm) return nullptr;
    if (str(call_obj(cm, "get_Name")) == "c_main") return cm;
    return find(cm, "c_main", 2);
}
Obj* param_of(Obj* agent) {
    Obj* deleg = get_obj(agent, "<InputDelegates>k__BackingField");
    Obj* flow = deleg ? get_obj(deleg, "<Flow>k__BackingField") : nullptr;
    return flow ? get_obj(flow, "_Param") : nullptr;
}
std::optional<int32_t> ret_i32(Obj* o, const char* name) {
    auto r = call(o, name);
    if (r.exception_thrown) return std::nullopt;
    return static_cast<int32_t>(r.dword);
}
// A type's own method of that name (never a parent's: a flow's parent runs for every flow of the game)
Method* own_method(TD* td, const char* name) {
    if (td) for (auto* m : td->get_methods()) if (m && m->get_name() && std::strcmp(m->get_name(), name) == 0) {
        // an empty body is a stub the game shares between many methods (common/shared_stub.hpp): never hooked
        if (shared_stub::is_shared_stub(static_cast<const uint8_t*>(m->get_function_raw()))) {
            logf("popup preview: %s.%s is a stub the game shares between many methods (an empty body): not hooked", td->get_full_name().c_str(), name);
            return nullptr;
        }
        return m;
    }
    return nullptr;
}

// ---- the copy, made inside the popup flow's update (R19) ----
// The template: the Costume row's right arrow PANEL (p_MouseDecideOperable_R: e_hit_mouse, e_tex_arrow_glow, e_tex_arrow). A
// lone element cannot be copied: the game's duplicate of the via.gui.Texture alone came out unfinished (seen 01/12: "stopped at
// step 2", status 9, three times); a control with its elements copies whole, as every other copy of ours. The picture is the
// copy's e_tex_arrow; its hit area and glow are hidden.
void* template_of(void* main) {
    void* row = find(main, "p_Spin_costume", 8);
    return find(row, "p_MouseDecideOperable_L", 2);    // the LEFT arrow: the right one is its mirror (see upright)
}
// The picture must not be mirrored: Wael 01/12, with the copy of the RIGHT arrow's panel, found the camera's left / right pan
// and the mouse's turn going the wrong way (everything horizontal: the model was drawn mirrored). The copy and its texture are
// given scale 1, 1 whatever the template had; what they had is logged once.
bool read_f(void* o, const char* getter, float* out, size_t n);
void upright(void* copy, void* tex) {
    static bool said = false;
    float a[3] = { 1, 1, 1 }, b[3] = { 1, 1, 1 };
    const bool ra = read_f(copy, "get_Scale", a, 3), rb = read_f(tex, "get_Scale", b, 3);
    if (!said) { said = true; logf("training popup: the picture's copy had scale %s%.2f, %.2f, its texture %s%.2f, %.2f: both set to 1, 1", ra ? "" : "(unread) ", a[0], a[1], rb ? "" : "(unread) ", b[0], b[1]); }
    if (copy && SF6CORE_HAS(A(), ui_set_scale)) A()->ui_set_scale(C(), copy, 1.0f, 1.0f, 1.0f);
    if (tex && SF6CORE_HAS(A(), ui_set_scale)) A()->ui_set_scale(C(), tex, 1.0f, 1.0f, 1.0f);
}
void* tex_of(void* copy) { return copy ? find(copy, kCopyTex, 1) : nullptr; }
// The name's template: the Costume row's value panel (p_TextList_*, holding the e_text that shows the outfit's name)
void* name_template(void* main) {
    Obj* row = static_cast<Obj*>(find(main, "p_Spin_costume", 8));
    int n = 0;
    for (Obj* c = row ? call_obj(row, "get_Child") : nullptr; c && n < 32; c = call_obj(c, "get_Next"), ++n)
        if (str(call_obj(c, "get_Name")).rfind("p_TextList", 0) == 0 && find(c, kNameText, 2)) return c;
    return nullptr;
}
void* name_text_of(void* copy) { return copy ? find(copy, kNameText, 2) : nullptr; }
void hide(void* e) { A()->ui_set_visible(C(), e, 0); A()->ui_set_force_invisible(C(), e, 1); }
// A copy of `tmpl` under c_main, hidden (dressed, placed and shown by the frame); its status and refusals counted
void* clone_into(void* main, void* tmpl, const char* name, std::atomic<int>& status, std::atomic<int>& refused) {
    if (!tmpl) { ++refused; status.store(-3000, std::memory_order_release); return nullptr; }
    void* c = nullptr;
    const SF6CoreStatus st = A()->ui_clone_control(C(), tmpl, main, name, &c);
    status.store(st == SF6CORE_OK && !c ? -1000 : static_cast<int>(st), std::memory_order_release);
    if (st != SF6CORE_OK || !c) { ++refused; return nullptr; }
    hide(c);
    return c;
}
void make_copy(Obj* agent) {
    if (!alive(agent)) return;
    void* main = main_panel(control_main(agent));
    if (!main) return;
    if (!find(main, kCopyName, 0) && g_refused.load() < kMaxRefused)
        if (void* c = clone_into(main, template_of(main), kCopyName, g_copy_status, g_refused))
            for (const char* n : { "e_hit_mouse", "e_tex_arrow_glow" })
                if (void* e = find(c, n, 1)) hide(e);
    for (TextCopy* tc : kTexts)
        if (!find(main, tc->name, 0) && tc->refused.load() < kMaxRefused)
            if (void* c = clone_into(main, name_template(main), tc->name, tc->status, tc->refused)) {
                // only its text: whatever else the panel holds stays hidden
                int n = 0;
                for (Obj* e = call_obj(static_cast<Obj*>(c), "get_Child"); e && n < 32; e = call_obj(e, "get_Next"), ++n)
                    if (str(call_obj(e, "get_Name")) != kNameText && !find(e, kNameText, 2)) hide(e);
            }
}
void post_flow_update(void**, REFrameworkTypeDefinitionHandle, unsigned long long) {
    if (g_closing.load(std::memory_order_relaxed)) return;
    g_hook_seen.store(g_frame ? g_frame : 1, std::memory_order_relaxed);
    const uintptr_t agent = g_copy_agent.exchange(0, std::memory_order_acq_rel);
    if (!agent || g_frame - g_copy_asked.load(std::memory_order_relaxed) > 2) return;   // older: asked again by the frame
    try { make_copy(reinterpret_cast<Obj*>(agent)); } catch (...) { ++g_refused; g_copy_status.store(-2000, std::memory_order_release); }   // /EHa: SEH too
}

// ---- the picture (LateUpdateBehavior, every write through the core) ----
void invoke(void* c, const char* sig, const SF6CoreArg& a) { A()->obj_invoke(C(), c, sig, &a, 1, nullptr); }
void set_enum(void* c, const char* sig, int64_t v) { SF6CoreArg a{}; a.type = SF6CORE_ARG_I64; a.v.i = v; invoke(c, sig, a); }
void set_single(void* c, const char* sig, double v) { SF6CoreArg a{}; a.type = SF6CORE_ARG_F64; a.v.f = v; invoke(c, sig, a); }
// The copy shows the room's render target: the band around the fighter, placed by its centre
bool dress(void* copy) {
    void* c = tex_of(copy);
    if (!c) {
        if (!g_rtt_logged) { g_rtt_logged = true; logf("training popup: 3D preview: the copy has no %s: no picture", kCopyTex); }
        return false;
    }
    Obj* h = capture::rtt();
    if (!h) {
        if (!g_rtt_logged) { g_rtt_logged = true; logf("training popup: 3D preview: the room's render target could not be made: no picture"); }
        return false;
    }
    const Place p = picture_place();
    set_enum(c, "set_ControlPoint(via.gui.ControlPoint)", g_cp_center);
    set_enum(c, "set_AssetType(via.gui.TextureAssetType)", kAssetTexture);
    SF6CoreArg a{}; a.type = SF6CORE_ARG_PTR; a.v.p = h;
    const SF6CoreStatus st = A()->obj_invoke(C(), c, "setTexture(via.render.TextureResourceHolder)", &a, 1, nullptr);
    if (st != SF6CORE_OK) {
        if (!g_rtt_logged) { g_rtt_logged = true; logf("training popup: 3D preview: the copy refused the render target (status %d): no picture", static_cast<int>(st)); }
        return false;
    }
    set_enum(c, "set_UVType(via.gui.UVValueType)", kUvRatio);
    set_single(c, "set_UVU(System.Single)", p.u);
    set_single(c, "set_UVV(System.Single)", p.v);
    set_single(c, "set_UVW(System.Single)", p.uw);
    set_single(c, "set_UVH(System.Single)", p.vh);
    return true;
}
bool read_f(void* o, const char* getter, float* out, size_t n) {
    if (!o) return false;
    auto r = call(static_cast<Obj*>(o), getter);
    if (r.exception_thrown) return false;
    std::memcpy(out, r.bytes.data(), n * sizeof(float));
    return true;
}
// Once a visit, its first frame shown: where the picture and the window are, for tuning (popup_preview_logic.hpp)
void log_place(void* main, void* c) {
    g_place_logged = true;
    float pc[3] = {}, pm[3] = {}, pw[3] = {}, sz[2] = {};
    const bool rc = read_f(c, "get_Position", pc, 3), rm = read_f(main, "get_Position", pm, 3);
    void* win = find(main, "c_WindowBG", 0);
    const bool rw = read_f(win, "get_Position", pw, 3), rs = read_f(find(win, "e_tex_base", 1), "get_Size", sz, 2);
    const Place p = picture_place();
    logf("training popup: 3D preview shown: picture centre %s%.0f, %.0f (asked %.0f, %.0f), %.0f x %.0f, target band u %.3f + %.3f; "
         "c_main at %s%.0f, %.0f; c_WindowBG at %s%.0f, %.0f (constant %.0f, %.0f); e_tex_base %s%.0f x %.0f (constant %.0f wide)",
         rc ? "" : "(unread) ", pc[0], pc[1], p.x, p.y, p.w, p.h, p.u, p.uw, rm ? "" : "(unread) ", pm[0], pm[1], rw ? "" : "(unread) ",
         pw[0], pw[1], kWinX, kWinY, rs ? "" : "(unread) ", sz[0], sz[1], kWinHalfW * 2);
}
// The picture on or off (written on a change, and every kRewrite frames while on: the place, size and colour are ours)
void show_picture(void* main, void* c, bool on) {
    if (!c) { g_shown = false; return; }
    if (on && g_dressed != reinterpret_cast<uintptr_t>(c)) {
        if (g_dress_failed || !dress(c)) { on = false; g_dress_failed = true; }
        else g_dressed = reinterpret_cast<uintptr_t>(c);
    }
    if (on == g_shown && (!on || g_frame - g_drawn_at < kRewrite)) return;
    if (on) {
        const Place p = picture_place();
        void* t = tex_of(c);
        upright(c, t);
        A()->ui_set_position(C(), c, p.x, p.y, 0);
        if (t) {
            A()->ui_set_color(C(), t, kColWhite);
            A()->ui_set_position(C(), t, 0, 0, 0);
            A()->ui_set_size(C(), t, p.w, p.h);
            A()->ui_set_force_invisible(C(), t, 0);
            A()->ui_set_visible(C(), t, 1);
        }
        A()->ui_set_force_invisible(C(), c, 0);
        A()->ui_set_visible(C(), c, 1);
        g_drawn_at = g_frame;
        if (!g_place_logged && main) log_place(main, c);
    } else {
        A()->ui_set_visible(C(), c, 0);
        A()->ui_set_force_invisible(C(), c, 1);
    }
    g_shown = on;
}
// The copy hidden, if its popup is still there (the popup closed: its GUI stays, the copy with it)
void hide_copy(Obj* agent) {
    void* main = alive(agent) ? main_panel(control_main(agent)) : nullptr;
    void* c = find(main, kCopyName, 0);
    if (!c) return;
    A()->ui_set_visible(C(), c, 0);
    A()->ui_set_force_invisible(C(), c, 1);
}

// ---- our texts: the outfit's name, the camera's hints (LateUpdateBehavior, every write through the core) ----
void hide_texts(Obj* agent) {
    void* main = alive(agent) ? main_panel(control_main(agent)) : nullptr;
    for (TextCopy* tc : kTexts) {
        if (void* c = find(main, tc->name, 0)) hide(c);
        tc->shown = false;
    }
}
// The guide bar's text at the bottom left (the visible InputGuide's c_guideBtn: an entry e_text_0_d_* / _g_*, else its template
// e_text_0), and its name
Obj* guide_text(std::string* name) {
    void* buf[4] = {};
    const uint32_t n = A()->ui_agents("InputGuide", buf, 4);
    for (uint32_t i = 0; i < n && i < 4; ++i) {
        Obj* ag = static_cast<Obj*>(buf[i]);
        Obj* cm = control_main(ag);
        bool ok = false;
        if (!cm || !call_bool(cm, "get_ActualVisible", {}, &ok) || !ok) continue;
        Obj* btn = static_cast<Obj*>(find(cm, "c_guideBtn", 8));
        Obj* tmpl = nullptr;
        int k = 0;
        for (Obj* c = btn ? call_obj(btn, "get_Child") : nullptr; c && k < 64; c = call_obj(c, "get_Next"), ++k) {
            const std::string nm = str(call_obj(c, "get_Name"));
            if (nm.rfind("e_text_0_d_", 0) == 0 || nm.rfind("e_text_0_g_", 0) == 0) { *name = nm; return c; }
            if (nm == "e_text_0") tmpl = c;
        }
        if (tmpl) { *name = "e_text_0"; return tmpl; }
    }
    return nullptr;
}
// Its look read (false: its font not readable: the constants then); a field not readable keeps the constant
bool read_look(Obj* t, TextLook& l) {
    const Ret slot = call(t, "get_FontSlot");
    float font[2] = {};
    if (slot.exception_thrown || !read_f(t, "get_FontSize", font, 2) || font[0] <= 0) return false;
    l.font_slot = static_cast<int32_t>(slot.dword);
    l.font[0] = font[0]; l.font[1] = font[1];
    read_f(t, "get_RasterSize", l.raster, 2);
    auto u32 = [&](const char* g, uint32_t& out) { const Ret r = call(t, g); if (!r.exception_thrown) out = r.dword; };
    auto f64 = [&](const char* g, double& out) { const Ret r = call(t, g); if (!r.exception_thrown) out = r.d; };
    auto flag = [&](const char* g, bool& out) { const Ret r = call(t, g); if (r.exception_thrown) return false; out = (r.byte & 1) != 0; return true; };
    u32("get_Color", l.color);
    read_f(t, "get_GlowBlurSize", l.glow_blur, 2);
    u32("get_GlowColor", l.glow_color);
    f64("get_GlowStrength", l.glow_strength);
    flag("get_ShadowEnable", l.shadow);
    read_f(t, "get_ShadowBlurSize", l.shadow_blur, 2);
    f64("get_ShadowDistance", l.shadow_distance);
    f64("get_ShadowRotation", l.shadow_rotation);
    f64("get_ShadowStrength", l.shadow_strength);
    flag("get_AutoRTL", l.auto_rtl);
    l.has_glow = flag("get_GlowEnable", l.glow);
    const Ret sc = call(t, "get_ShadowColor");
    if (!sc.exception_thrown) { l.has_shadow_color = true; l.shadow_color = sc.dword; }
    return true;
}
std::string g_look_said;                                   // the look's source last logged
// The look our texts take: the guide's text's, read now when it is on screen, else the constants (logged when the source changes)
TextLook look() {
    TextLook l;
    std::string name;
    Obj* g = guide_text(&name);
    const bool read = g && read_look(g, l);
    if (!read) l = TextLook{};
    char said[200];
    if (read) std::snprintf(said, sizeof said, "read from the guide bar's %s: font slot %lld, size %.0f, raster %.0f", name.c_str(),
                            static_cast<long long>(l.font_slot), l.font[0], l.raster[0]);
    else std::snprintf(said, sizeof said, "the guide bar's text %s: its values read 01/12 (font slot 2, size 23, raster 46)",
                       g ? "not readable" : "not found");
    if (g_look_said != said) { g_look_said = said; logf("training popup: our texts in the guide bar's look, %s", said); }
    return l;
}
void apply_look(void* t, const TextLook& l) {
    set_enum(t, "set_FontSlot(via.gui.FontSlot)", l.font_slot);
    auto value = [&](const char* sig, const void* v) {          // value types go by address (via.Size, via.Color)
        SF6CoreArg a{}; a.type = SF6CORE_ARG_PTR; a.v.p = const_cast<void*>(v);
        A()->obj_invoke(C(), t, sig, &a, 1, nullptr);
    };
    float font[2] = { l.font[0], l.font[1] }, raster[2] = { l.raster[0], l.raster[1] };
    value("set_FontSize(via.Size)", font);
    value("set_RasterSize(via.Size)", raster);
    A()->ui_set_color(C(), t, l.color);                         // Color and its corners (ColorTop...)
    if (l.has_glow) set_enum(t, "set_GlowEnable(System.Boolean)", l.glow ? 1 : 0);
    float gb[2] = { l.glow_blur[0], l.glow_blur[1] };
    value("set_GlowBlurSize(via.Size)", gb);
    uint32_t gc = l.glow_color;
    value("set_GlowColor(via.Color)", &gc);
    set_single(t, "set_GlowStrength(System.Single)", l.glow_strength);
    set_enum(t, "set_ShadowEnable(System.Boolean)", l.shadow ? 1 : 0);
    if (l.has_shadow_color) { uint32_t sc = l.shadow_color; value("set_ShadowColor(via.Color)", &sc); }
    float sb[2] = { l.shadow_blur[0], l.shadow_blur[1] };
    value("set_ShadowBlurSize(via.Size)", sb);
    set_single(t, "set_ShadowDistance(System.Single)", l.shadow_distance);
    set_single(t, "set_ShadowRotation(System.Single)", l.shadow_rotation);
    set_single(t, "set_ShadowStrength(System.Single)", l.shadow_strength);
    set_enum(t, "set_AutoRTL(System.Boolean)", l.auto_rtl ? 1 : 0);
}
// A text by its right middle, right-aligned in a region wider than any line, at full size (never squeezed nor cut), in the
// guide bar's look, and plain text only (the copy's message link cut: one way of writing per control). Once per copy.
void style_text(void* main, void* t) {
    apply_look(t, look());
    // a copy made while the row's long name was sliding (name_scroll.cpp) carries its clip: the Color row's value text's own instead
    float r[4] = {}, ref[4] = {};
    if (read_f(t, "get_ScissorRect", r, 4) && r[1] == scroll::kClipTop && r[3] == scroll::kClipBottom &&
        read_f(find(find(main, "p_Spin_color", 8), "e_text", 8), "get_ScissorRect", ref, 4)) {
        SF6CoreArg a{}; a.type = SF6CORE_ARG_PTR; a.v.p = ref;     // via.Rect goes by address, as every value type
        A()->obj_invoke(C(), t, "set_ScissorRect(via.Rect)", &a, 1, nullptr);
    }
    set_enum(t, "set_ControlPoint(via.gui.ControlPoint)", g_cp_right);
    set_enum(t, "set_PageAlignment(via.gui.PageAlignment)", g_pa_right);
    set_enum(t, "set_AutoRegionFit(via.gui.RegionFitType)", 0);
    set_enum(t, "set_AutoWrap(System.Boolean)", 0);
    float region[2] = {};
    const float h = read_f(t, "get_RegionSize", region, 2) && region[1] > 1 ? region[1] : kNameRegionH;
    A()->ui_set_region_size(C(), t, kNameRegionW, h);
    uint8_t mid[16] = {};
    if (SF6CORE_HAS(A(), ui_get_message_id) && A()->ui_get_message_id(t, mid) == SF6CORE_OK) {
        bool any = false;
        for (uint8_t b : mid) any = any || b != 0;
        const uint8_t none[16] = {};
        if (any) A()->ui_set_message_id(C(), t, none);
    }
}
// A text of ours on or off; `text` written when it changed (place and colour on a change, and every kRewrite frames while on)
void show_text(void* main, TextCopy& tc, const std::string& text, bool on) {
    void* c = find(main, tc.name, 0);
    void* t = name_text_of(c);
    if (!c || !t) {
        if (c && on && !tc.logged) { tc.logged = true; logf("training popup: %s: its copy has no %s: not shown", tc.what, kNameText); }
        tc.shown = false;
        return;
    }
    on = on && !text.empty();
    if (on && tc.styled != reinterpret_cast<uintptr_t>(c)) {
        style_text(main, t);
        tc.styled = reinterpret_cast<uintptr_t>(c);
        tc.written.clear();
        tc.shown = false;
    }
    if (on && tc.written != text) { A()->ui_set_text(C(), t, text.c_str()); tc.written = text; }
    if (on == tc.shown && (!on || g_frame - tc.drawn_at < kRewrite)) return;
    if (on) {
        A()->ui_set_position(C(), c, tc.x, tc.y, 0);
        A()->ui_set_position(C(), t, 0, 0, 0);
        A()->ui_set_force_invisible(C(), t, 0);
        A()->ui_set_visible(C(), t, 1);
        A()->ui_set_force_invisible(C(), c, 0);
        A()->ui_set_visible(C(), c, 1);
        tc.drawn_at = g_frame;
    } else {
        hide(c);
    }
    tc.shown = on;
}
// The camera's hints: while the camera is on for the shown model, the glyphs of the device the game's guide shows (its
// mode; unknown: the camera's last input)
void show_hints(void* main, bool on) {
    if (on && (g_hints_pad < 0 || g_frame % 10 == 0)) {
        const int gp = rto::menu::guide_pad();
        g_hints_pad = gp >= 0 ? gp : rto::camera::pad_last() ? 1 : 0;
    }
    const std::string text = on ? hints_text(g_hints_pad == 1, words::tr(words::W::CameraRotate), words::game(words::G::HintMove),
                                             words::game(words::G::HintZoom))
                                : std::string();
    show_text(main, g_hints_tc, text, on);
}

// ---- the rows ----
std::string color_text(void* main) {
    void* row = find(main, "p_Spin_color", 8);
    void* text = find(row, "e_text", 8);
    Obj* s = text ? call_obj(static_cast<Obj*>(text), "get_Message") : nullptr;
    return s ? str(s) : std::string();
}
const std::vector<EntryLabel>& entries_of(int fid, int cos) {
    if (fid != g_entries_fid || cos != g_entries_cos || g_frame - g_entries_at >= kEntriesEvery) {
        g_entries_fid = fid;
        g_entries_cos = cos;
        g_entries_at = g_frame;
        g_entries.clear();
        for (const colormod::Entry& e : colormod::entries(fid, cos)) g_entries.push_back({ e.label, e.id });
    }
    return g_entries;
}
void read_pick(void* main, Obj* mfs) {
    int32_t fid = -1;
    get_i32(mfs, "FighterId", fid);
    const auto cos = ret_i32(mfs, "GetCostumeId"), col = ret_i32(mfs, "GetColorId");
    // the Color Mod's DI mode or our costume options borrow the popup's rows: its Color row shows something else meanwhile
    const bool held = rto::select::claim(g_target, 0, -1) != 0;
    const std::string text = held ? std::string() : color_text(main);
    const std::vector<EntryLabel> none;
    const bool known = fid > 0 && cos && *cos >= 0;
    const Pick p = preview_pick(fid, cos.value_or(-1), col.value_or(-1), text, known ? entries_of(fid, *cos) : none,
                                words::game(words::G::Random), fid > 0 ? costumes::random_outfit(fid) : -1, held, g_pick);
    if (!p.fid && !g_unread_logged) {
        g_unread_logged = true;
        logf("training popup: 3D preview: the popup's fighter / costume / colour not read (fighter %d, costume %d, colour %d): no picture", fid,
             cos.value_or(-1), col.value_or(-1));
    }
    if (!(p == g_pick)) {
        logf("training popup: 3D preview wants fighter %d costume %d colour %d%s (rows: costume %d, colour %d \"%s\"%s)", p.fid, p.cos, p.col,
             p.cm.empty() ? "" : (" + Color Mod " + p.cm).c_str(), cos.value_or(-1), col.value_or(-1), text.c_str(),
             held ? ", rows held by a mode" : "");
        g_pick = p;
    }
    // the outfit's name: Fighter Settings' (the options manifest's label, our outfits.json label, else the Costume row's text);
    // the row is not read while a mode borrows it (the same outfit keeps its name)
    const int c = cos.value_or(-1);
    std::string row;
    if (!held) {
        void* text_ctrl = find(find(main, "p_Spin_costume", 8), "e_text", 8);
        Obj* m = text_ctrl ? call_obj(static_cast<Obj*>(text_ctrl), "get_Message") : nullptr;
        row = m ? str(m) : std::string();
    }
    const char* what = "";
    const std::string now = fid > 0 && c >= 0 ? fsname::outfit_name(fid, c, row, &what) : std::string();
    const std::string name = name_shown(now, held, fid == g_name_fid && c == g_name_cos, g_name);
    if (name != g_name) logf("training popup: outfit name \"%s\" (fighter %d outfit %d: %s)", name.c_str(), fid, c,
                             name == now ? what : "kept while a mode borrows the rows");
    g_name = name;
    g_name_fid = fid;
    g_name_cos = c;
}

// ---- the camera (rto_camera.cpp): only while the picture shows ----
void drive_camera(bool shown) {
    if (!shown) { rto::camera::close_popup(); return; }
    Obj* crf = capture::fighter(capture::kPopup);
    Obj* model = crf ? call_obj(crf, "get_FighterObj") : nullptr;
    const char* why = nullptr;
    const Place p = picture_place();
    if (rto::camera::open_popup(model, 960 + p.x - p.w / 2, &why)) { rto::camera::tick(); return; }   // the mouse: over the picture
    Obj* key = model ? model : reinterpret_cast<Obj*>(1);   // (1: no model)
    if (key != g_cam_refused) {
        g_cam_refused = key;
        logf("training popup: camera off for this model (%s)", why ? why : "?");
    }
}

// ---- a visit ----
void begin(Obj* agent, Obj* flow) {
    g_up = true;
    g_agent = agent;
    g_flow = flow;
    g_read_at = g_first_ask = g_drawn_at = 0;
    g_shown = false;
    g_dressed = 0;
    g_held_logged = g_copy_logged = g_unread_logged = g_place_logged = g_main_logged = g_dress_failed = false;
    g_pick = Pick{};
    g_ready_at = 0;
    g_dress_logged = false;
    g_name.clear();
    g_name_fid = g_name_cos = -1;
    for (TextCopy* tc : kTexts) visit_reset(*tc);
    g_hints_pad = -1;
    int32_t t = 0;
    g_target = get_i32(flow, "SettingTargetPlayerIndex", t) && t == 1 ? 2 : 1;
    const int mode = costumes::battle_mode();
    const bool net = costumes::online();
    g_training = mode == kTrainingMode && !net;
    const uint32_t seen = g_hook_seen.load(std::memory_order_relaxed);
    if (g_training)
        logf("training popup: up (P%d's settings): its 3D preview follows the Costume and Color rows (the popup's update %s)", g_target,
             seen && g_frame - seen <= kHookWindow ? "seen" : "NOT seen: no picture copy can be made");
    else
        logf("training popup: up (P%d's settings) outside offline Training (game mode %d%s): no 3D preview", g_target, mode, net ? ", online" : "");
}
void end(const char* why) {
    rto::camera::close_popup();                    // its position put back while the room still lives
    g_cam_refused = nullptr;
    if (g_training) {
        capture::stop(capture::kPopup, why);       // the room given back (logged when there was one), the Color Mod's request gone
        rto::popup_preview_end();                  // its model no longer dressed (its option files given back)
        logf("training popup: 3D preview stopped (%s)", why);
    }
    hide_copy(g_agent);
    hide_texts(g_agent);
    g_up = false;
    g_training = false;
    g_agent = g_flow = nullptr;
    g_shown = false;
    g_dressed = 0;
    g_copy_agent.store(0, std::memory_order_release);
}

void tick() {
    void* buf[4] = {};
    const uint32_t na = A()->ui_agents(kAgent, buf, 4);
    Obj* agent = na ? static_cast<Obj*>(buf[0]) : nullptr;  // the first one (the Color Mod's and rto_select's rule)
    Obj* cm = control_main(agent);
    bool ok = false;
    const bool shown = cm && call_bool(cm, "get_ActualVisible", {}, &ok) && ok;
    Obj* flow = shown ? param_of(agent) : nullptr;
    Obj* mfs = flow ? get_obj(flow, "MatchingFighterSetting") : nullptr;
    if (!shown || !alive(flow) || !alive(mfs)) {
        if (g_up) end("the popup closed");
        return;
    }
    if (agent != g_agent || flow != g_flow) {
        if (g_up) end("the popup was rebuilt");
        begin(agent, flow);
    }
    if (!g_training) return;
    void* main = main_panel(cm);
    if (!main) {
        if (!g_main_logged) { g_main_logged = true; logf("training popup: 3D preview: no c_main in the popup: no picture"); }
        return;
    }
    if (!g_read_at || g_frame - g_read_at >= kReadEvery) { g_read_at = g_frame; read_pick(main, mfs); }
    // the copies (the picture's panel, the name's): asked of the popup part's update until they are there
    void* pic = find(main, kCopyName, 0);
    const bool ask_pic = !pic && g_refused.load() < kMaxRefused;
    bool ask = ask_pic;
    const uint32_t seen = g_hook_seen.load(std::memory_order_relaxed);
    const char* update = seen && g_frame - seen <= kHookWindow ? "seen" : "not seen";
    for (TextCopy* tc : kTexts) {
        const bool have = find(main, tc->name, 0) != nullptr;
        if (!have && tc->refused.load() < kMaxRefused) {
            ask = true;
            if (!tc->ask) tc->ask = g_frame;
            if (!tc->logged && g_frame - tc->ask > kCopyWait) {
                tc->logged = true;
                logf("training popup: %s: no copy a second after it was asked (status %d, refused %d, the popup's update %s; -3000: "
                     "no p_TextList_* value panel in the Costume row): not shown", tc->what, tc->status.load(), tc->refused.load(), update);
            }
        } else if (!have && !tc->refused_logged) {
            tc->refused_logged = true;
            logf("training popup: %s: %d copies refused (status %d): not shown this session", tc->what, tc->refused.load(), tc->status.load());
        }
    }
    if (ask) {
        g_copy_asked.store(g_frame, std::memory_order_relaxed);
        g_copy_agent.store(reinterpret_cast<uintptr_t>(agent), std::memory_order_release);
    }
    if (ask_pic) {
        if (!g_first_ask) g_first_ask = g_frame;
        if (!g_copy_logged && g_frame - g_first_ask > kCopyWait) {
            g_copy_logged = true;
            logf("training popup: 3D preview: no picture copy a second after it was asked (status %d, refused %d, the popup's update %s): "
                 "no picture", g_copy_status.load(), g_refused.load(), update);
        }
    } else if (!pic && !g_refused_logged) {
        g_refused_logged = true;
        logf("training popup: 3D preview: %d picture copies refused (status %d): no picture for this session", g_refused.load(), g_copy_status.load());
    }
    show_text(main, g_name_tc, g_name, true);
    // the room: one owner at a time (Replays > Settings' page is the other)
    if (!capture::claim(capture::kPopup)) {
        if (!g_held_logged) { g_held_logged = true; logf("training popup: 3D preview: the capture room is held by the Replays tab: no picture"); }
        show_picture(main, pic, false);
        show_hints(main, false);
        return;
    }
    rto::popup_preview(g_target - 1);              // its fighter wears the popup's side's costume options (rto.hpp)
    // the room is loaded only once the picture's copy is there (no model loaded for a picture that cannot show)
    if (pic) capture::want(capture::kPopup, g_pick.fid, g_pick.cos, g_pick.col, g_pick.cm);
    else capture::want(capture::kPopup, 0, 0, 0, std::string());
    capture::frame(capture::kPopup);
    // A model shows once it wears its costume options (the saved ones, or this visit's pending ones), so that it never shows
    // the outfit's defaults first; kDressWait frames after it was ready it shows anyway (logged). Once shown it stays (a row
    // stepped in the options mode swaps its parts in place).
    const bool ready = pic && capture::showing(capture::kPopup);
    bool on = ready;
    if (!ready) {
        g_ready_at = 0;
        g_dress_logged = false;
    } else if (!g_shown) {
        if (!g_ready_at) g_ready_at = g_frame;
        const char* why = nullptr;
        if (!rto::popup_preview_dressed(capture::fighter(capture::kPopup), &why)) {
            if (g_frame - g_ready_at < kDressWait) on = false;
            else if (!g_dress_logged) {
                g_dress_logged = true;
                logf("training popup: 3D preview shown before its costume options were on the model (%s, %u frames after it was ready)",
                     why ? why : "?", g_frame - g_ready_at);
            }
        }
    }
    show_picture(main, pic, on);
    drive_camera(g_shown);
    show_hints(main, g_shown && rto::camera::popup());
}

void init() {
    const SF6CoreAPI* a = A();
    if (!a || !C() || !SF6CORE_HAS(a, ui_clone_control) || !SF6CORE_HAS(a, ui_agents)) {
        logf("training popup: 3D preview off (needs the Native Core with ui_clone_control, 0.8.2)");
        return;
    }
    std::string text = read_file(kSettings);
    if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) text.erase(0, 3);   // saved by an editor with a BOM
    Json j;
    if (!text.empty() && json_parse(text, j))
        if (const Json* k = j.get(kSwitch); k && k->kind == Json::Bool && !k->b) {
            logf("training popup: 3D preview off (settings.json \"%s\": false)", kSwitch);
            return;
        }
    auto* tdb = api().tdb();
    if (TD* cp = tdb->find_type("via.gui.ControlPoint"))
        if (auto* fld = cp->find_field("CenterCenter")) g_cp_center = fld->get_data<int32_t>(nullptr);
    if (g_cp_center < 0) {
        logf("training popup: 3D preview off (no via.gui.ControlPoint.CenterCenter)");
        return;
    }
    if (TD* cp = tdb->find_type("via.gui.ControlPoint"))
        if (auto* fld = cp->find_field("RightCenter")) g_cp_right = fld->get_data<int32_t>(nullptr);
    if (TD* pa = tdb->find_type("via.gui.PageAlignment"))
        if (auto* fld = pa->find_field("RightCenter")) g_pa_right = fld->get_data<int32_t>(nullptr);
    // The copy is made in the popup PART's own update (app.UIPartsMatchingFighterSetting.OnUpdate, run by the GUI's parts
    // manager). Not the flow's Wait.OnUpdate: a duplicate asked there comes out unfinished (seen 01/12: status 9, step 2, for a
    // texture and for a panel alike; the popup's arrow copies of rto_select, made there, are refused the same way).
    Method* upd = own_method(tdb->find_type("app.UIPartsMatchingFighterSetting"), "OnUpdate");
    if (!upd || !upd->get_function_raw() || !upd->add_hook(hook_pass, post_flow_update, false)) {
        logf("training popup: 3D preview off (app.UIPartsMatchingFighterSetting.OnUpdate not hooked)");
        return;
    }
    g_ok = true;
    const Place p = picture_place();
    logf("training popup: 3D preview on (offline Training's pause menu > Character Select: the rows' fighter right of the window, "
         "centre %.0f, %.0f in c_main, %.0f x %.0f; settings.json \"%s\": false turns it off)", p.x, p.y, p.w, p.h, kSwitch);
}

}  // namespace

void frame() {
    if (!g_init) { g_init = true; try { init(); } catch (...) { logf("training popup: 3D preview: EXCEPTION at init: off"); } }
    if (!g_ok) return;
    const uint32_t seen = g_hook_seen.load(std::memory_order_relaxed);
    if (!g_up && !(seen && g_frame - seen <= kHookWindow) && g_frame % kLookEvery != 0) return;
    try {
        tick();
    } catch (...) {
        ++g_faults;
        logf("training popup: 3D preview: EXCEPTION (%d)", g_faults);
        try { if (g_up) end("exception"); } catch (...) {}
        if (g_faults >= kMaxFaults) { g_ok = false; logf("training popup: 3D preview off for the session (%d faults)", g_faults); }
    }
}

}  // namespace slots::popuppreview
