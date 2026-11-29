// SF6 Slots -- music titles are never squeezed: the game's music lists keep every title at its full size; the focused row's title
// slides inside its place, the others are clipped at their place's edge, and the screen's own title of the focused track (the
// right panel) slides too. House rule (Wael): text is never squeezed nor cut, it scrolls.
//
// Read in game (29/11, MusicTitleProbe, the gallery's Music list, GUI ui51100): a list row is a via.gui.SelectItem of the ScrollList
// p_ScrollList_0_v, made from its item p_BGMListItem_ (the rows item1..N and that item itself are in service while visible); its
// title is a via.gui.Text e_text_name (FontSize 23, region 518 x 38, ControlPoint / PageAlignment 4: left, middle) whose
// AutoRegionFit (3) shrinks a long title into the region. The right panel's title is c_detail/e_text_name (FontSize 26, region
// 666 x 39, centred), fitted the same way.
//
// The class, not the screen: every GUI whose view holds the row item p_BGMListItem_ is a music list (the gallery's, the Battle Hub's,
// the playlist tabs, the Character BGM picker: whichever use that row). Its GameObject name is learnt once, when the agent registry
// changes (a walk of each GUI not yet classified); after that, as every module here (R35), the controls are found by name each time.
// Titles of the game's own tracks are treated as the added ones.
//
// The texts are the name scroller's (name_scroll.cpp): its fit off and its region left as the game's, measured once at full size,
// slid by Position + ScissorRect, all of it put back when the row shows another title, hides, or the screen closes. Nothing is
// created, no row is shown or hidden: only rows the ScrollList has in service (visible) are changed.
//
// Cost: while a music list is on screen, its SelectedIndex and the right panel's title are read each frame (a change: every row
// at once); every row every 4 frames (a row the list recycled under the wheel); the focused row and the right panel each frame
// while they slide. Off screen: a registry check every 15 frames.
#include "slots.hpp"
#include "slots_ui.hpp"
#include "music_titles.hpp"
#include "music_rows_logic.hpp"
#include "name_scroll.hpp"

#include <map>
#include <set>
#include <cstring>
#include <iterator>
#include <unordered_map>

namespace slots::musictitles {
namespace {

constexpr uint32_t kIdlePoll = 15;         // frames between looks while no music list is on screen
constexpr uint32_t kRowsEvery = 4;         // every row looked at, at least every so many frames
constexpr uint32_t kScanEvery = 30;        // the GUIs classified again at most this often (only when the agent registry changed)
constexpr int kMaxRows = 64;
constexpr int kAgents = 2;
// The rows of the game's music lists: the list's own item, its title (or a second name), the screen's title of the focused track.
// by_index: a row is in service when its SelectItem.ListIndex is below the list's count and the game wrote it a title (PC1's
// static read, 29/11: app.UIFlowCharaBgmSetting.UIParam.UpdateBgmList walks every pooled row and gives ListIndex < count its
// record's title, hGUI.setTextMessage on UIPartsCharaBgmListItem._TextName, no Visible test); otherwise the title text must be
// ActualVisible (the gallery's ScrollList, read in game). diag: one log line per row and per change of what is read on it.
// diag is a test-build switch (off in releases): its line holds the scroller's slide place, so a scrolling title would log every pass.
struct Kind { const char* item; const char* title; const char* title2; const char* detail; bool by_index; bool diag; };
constexpr Kind kKinds[] = {
    // the music player (one prefab, gui/wt/ui51100: the gallery, the Device menu, Training): a ScrollList, a right panel
    { "p_BGMListItem_", "e_text_name", nullptr, "c_detail", false, false },
    // Character BGM setting (ui02700, CharaBgmSetting: Options > Audio, Battle Settings, stage select): the song grid of the popup
    { "p_CharaBgmListItem_bgm", "e_txt_title", "e_text_name", nullptr, true, false },
    // Character BGM select (ui02701, CharaBgmSelect, app.UIFlowCharaBgmSelect): its own rows; the title's name not read yet
    { "p_CharaBgmSelectListItem_bgm", "e_txt_title", "e_text_name", nullptr, true, false },
};
void* title_of(void* row, const Kind& kd);

struct Seen { std::string msg; int state = 0; };
struct Screen {
    bool active = false;
    std::unordered_map<uintptr_t, Seen> texts;   // the texts this module drove: compared and forgotten by address, never reached by it
    int sel = -2;
    std::string detail;
    uint32_t rows_at = 0;
    int focus_ordinal = -1;                       // the focused row's place among the list's children, from the last pass
    bool focus_logged = false, mismatch_logged = false;
    std::map<int, std::string> diag;              // diag kinds: per row place, what was last logged of it
    int diag_sel = -3;
};

std::map<std::string, int> g_music;               // GUI GameObject name -> its row kind (kKinds)
std::set<std::string> g_other;                    // GUI GameObject names without a music row
std::map<std::string, Screen> g_screens;          // by "<GUI name>#<agent>"
uint32_t g_frame = 0, g_reg_gen = 0xFFFFFFFFu, g_scan_at = 0;
bool g_init = false;
Method* m_list_index = nullptr;

const SF6CoreAPI* A() { return ui::core(); }

bool drawn(Obj* agent) {
    Obj* go = call_obj(agent, "get_GameObject");
    bool ok = false;
    const bool d = go && call_bool(go, "get_DrawSelf", {}, &ok);
    return ok && d;
}
bool shown(Obj* c) {
    bool ok = false;
    const bool v = c && call_bool(c, "get_ActualVisible", {}, &ok);
    return ok && v;
}
int i32_of(Method* m, Obj* o) {
    if (!m || !o) return -1;
    const Ret r = call(m, o);
    return r.exception_thrown ? -1 : static_cast<int32_t>(r.dword);
}
std::string name_of(Obj* c) { return c ? str(call_obj(c, "get_Name")) : std::string(); }
std::string floats(Obj* o, const char* m, int n) {
    const Ret r = call(o, m);
    if (r.exception_thrown) return "(no " + std::string(m) + ")";
    float v[4] = {};
    std::memcpy(v, r.bytes.data(), sizeof(float) * static_cast<size_t>(n));
    char b[64];
    if (n == 2) snprintf(b, sizeof b, "%.1f x %.1f", v[0], v[1]); else snprintf(b, sizeof b, "%.1f", v[0]);
    return b;
}
std::string bool_of(Obj* o, const char* m) {
    bool ok = false;
    const bool v = call_bool(o, m, {}, &ok);
    return ok ? (v ? "1" : "0") : "?";
}
// A diag kind's row: everything read on it and the decision, logged when it changes (DisplaySize only shown, not compared)
void diag_row(Screen& sc, const char* gui, int ordinal, Obj* row, void* text, int list_index, bool in_service, bool focused, const char* why_not) {
    std::string key = "row " + std::to_string(ordinal) + " " + name_of(row) + ": ListIndex " + std::to_string(list_index) +
                      ", row ActualVisible " + bool_of(row, "get_ActualVisible") + " Visible " + bool_of(row, "get_Visible");
    std::string shown_w;
    if (!text) key += ", no " + std::string("title text");
    else {
        Obj* t = static_cast<Obj*>(text);
        const Ret fit = call(t, "get_AutoRegionFit");
        key += ", text ActualVisible " + bool_of(t, "get_ActualVisible") + " Visible " + bool_of(t, "get_Visible") + ", \"" +
               str(call_obj(t, "get_Message")) + "\", fit " + (fit.exception_thrown ? std::string("?") : std::to_string(static_cast<int32_t>(fit.dword))) +
               ", region " + floats(t, "get_RegionSize", 2) + ", font " + floats(t, "get_FontSize", 2) + ", " + namescroll::describe(text);
        shown_w = ", DisplaySize " + floats(t, "get_DisplaySize", 2);
    }
    const int st = text ? namescroll::state_of(text) : 0;
    key += std::string(", decision: ") + (!in_service ? std::string("not in service (") + why_not + "): left as the game has it"
                                                      : std::string(focused ? "focused: " : "not focused: ") + musicrows::state_name(st));
    auto it = sc.diag.find(ordinal);
    if (it != sc.diag.end() && it->second == key) return;
    sc.diag[ordinal] = key;
    logf("music titles: %s diag %s%s", gui, key.c_str(), shown_w.c_str());
}

void init() {
    g_init = true;
    TD* t_item = api().tdb()->find_type("via.gui.SelectItem");
    m_list_index = t_item ? method_of(t_item, "get_ListIndex", 0) : nullptr;
    logf("music titles: the focused row from %s", m_list_index
             ? "the list's SelectedIndex and SelectItem.ListIndex, checked against the screen's own title of the track"
             : "the screen's own title of the track only (via.gui.SelectItem.get_ListIndex not found)");
}
// A row's title text: its title name, else the kind's second name
void* title_of(void* row, const Kind& kd) {
    if (!row) return nullptr;
    void* t = A()->ui_find_child(row, kd.title, 2);
    return t || !kd.title2 ? t : A()->ui_find_child(row, kd.title2, 2);
}
// The list's count of records (via.gui.ItemsControl): looked up once per type by its likely names, never called when absent; -1 unknown
int list_count_of(Obj* list) {
    static std::unordered_map<TD*, Method*> by_type;
    TD* td = list ? list->get_type_definition() : nullptr;
    if (!td) return -1;
    auto it = by_type.find(td);
    if (it == by_type.end()) {
        Method* m = nullptr;
        const char* found = nullptr;
        for (const char* n : { "get_ItemNum", "get_ItemCount", "get_Count", "get_ListCount" })
            if (!m && (m = method_of(td, n, 0)) != nullptr) found = n;
        logf("music titles: %s's count: %s", td->get_full_name().c_str(), found ? found : "no getter found (a row is in service by its ListIndex >= 0 and its title)");
        it = by_type.emplace(td, m).first;
    }
    return it->second ? i32_of(it->second, list) : -1;
}
// The list's get_SelectedIndex (a via.gui.ScrollList or ScrollGrid): looked up once per type, never called when absent
Method* sel_method(Obj* list) {
    static std::unordered_map<TD*, Method*> by_type;
    TD* td = list ? list->get_type_definition() : nullptr;
    if (!td) return nullptr;
    auto it = by_type.find(td);
    if (it != by_type.end()) return it->second;
    Method* m = method_of(td, "get_SelectedIndex", 0);
    logf("music titles: %s.get_SelectedIndex %s", td->get_full_name().c_str(), m ? "found" : "not found: the screen's title alone tells the focus");
    return by_type[td] = m;
}

// The GUIs holding the music row: learnt by name when the agent registry changes
void classify() {
    const uint32_t gen = A()->ui_registry_gen();
    if (gen == g_reg_gen || g_frame - g_scan_at < kScanEvery) return;
    g_reg_gen = gen;
    g_scan_at = g_frame;
    static TD* t_gui = api().tdb()->find_type("via.gui.GUI");
    Obj* guis = find_components(t_gui);
    for (int i = 0, n = list_count(guis); i < n; ++i) {
        Obj* gui = list_item(guis, i);
        const std::string name = gui ? name_of(call_obj(gui, "get_GameObject")) : std::string();
        if (name.empty() || g_music.count(name) || g_other.count(name)) continue;
        Obj* view = call_obj(gui, "get_View");
        if (!view || !call_obj(view, "get_Child")) { g_reg_gen = 0xFFFFFFFFu; continue; }   // not built yet: again in 30 frames
        int kind = -1;
        for (int k = 0; k < static_cast<int>(std::size(kKinds)) && kind < 0; ++k)
            if (A()->ui_find_child(view, kKinds[k].item, 8)) kind = k;
        if (kind < 0) { g_other.insert(name); continue; }
        g_music[name] = kind;
        void* ag[kAgents] = {};
        const uint32_t na = A()->ui_agents(name.c_str(), ag, kAgents);
        logf("music titles: GUI %s holds the music list's row (%s)%s", name.c_str(), kKinds[kind].item,
             na ? ": its titles keep their size" : ", but no agent of that name: not handled (tell the plugin's author)");
    }
}

// One text driven, its change logged once per state and title
void drive(Screen& sc, const char* gui, void* text, Obj* row, bool move, const std::string* msg_read, uint32_t poll = 1, bool check_visible = true) {
    namescroll::drive_list(text, move, poll, check_visible);
    const int st = namescroll::state_of(text);
    if (st == 1) return;                                  // measuring: said when it settles
    const uintptr_t key = reinterpret_cast<uintptr_t>(text);
    auto it = sc.texts.find(key);
    const int before = it == sc.texts.end() ? 0 : it->second.state;
    if (st == 0 && before == 0) return;                   // as the game has it, never changed: nothing to say or keep
    const std::string msg = msg_read ? *msg_read : str(call_obj(static_cast<Obj*>(text), "get_Message"));
    if (it != sc.texts.end() && before == st && it->second.msg == msg) return;
    const std::string where = row ? name_of(row) : std::string("the screen's title");
    if (st == 0) {
        logf("music titles: %s %s: put back as the game has it (\"%s\" %s)", gui, where.c_str(), it->second.msg.c_str(),
             it->second.msg != msg ? "replaced by another title" : "fits, or hidden");
        sc.texts.erase(key);
        return;
    }
    if (before != 0 && it->second.msg != msg)   // the row recycled: the scroller put it back, then took the new title
        logf("music titles: %s %s: \"%s\" put back, now \"%s\": %s", gui, where.c_str(), it->second.msg.c_str(), msg.c_str(), musicrows::state_name(st));
    else
        logf("music titles: %s %s: \"%s\": %s", gui, where.c_str(), msg.c_str(), musicrows::state_name(st));
    sc.texts[key] = Seen{ msg, st };
}

// The screen closed (still there): every text back as the game has it
void close(Screen& sc, Obj* cm, const char* gui, const Kind& kd) {
    size_t n = 0;
    auto put_back = [&](void* text) {
        if (!text || !sc.texts.count(reinterpret_cast<uintptr_t>(text))) return;
        namescroll::release(text);
        ++n;
    };
    if (cm) {
        if (void* det = kd.detail ? A()->ui_find_cached(cm, kd.detail) : nullptr) put_back(A()->ui_find_child(det, kd.title, 2));
        void* item = A()->ui_find_cached(cm, kd.item);
        Obj* list = item ? call_obj(static_cast<Obj*>(item), "get_Parent") : nullptr;
        int guard = 0;
        for (Obj* row = list ? call_obj(list, "get_Child") : nullptr; row && guard < kMaxRows; row = call_obj(row, "get_Next"), ++guard)
            put_back(title_of(row, kd));
    }
    // a text not found again by name: its state forgotten (not reached)
    for (auto& [addr, s] : sc.texts) if (namescroll::state_of(reinterpret_cast<void*>(addr)) != 0) namescroll::forget(reinterpret_cast<void*>(addr));
    if (!sc.texts.empty() || kd.diag) logf("music titles: %s closed: %zu title(s) put back as the game has them", gui, n);
    sc = Screen{};
}

// The screen's agent gone (freed): its texts' states dropped, nothing touched
void gone(Screen& sc, const char* gui) {
    for (auto& [addr, s] : sc.texts) namescroll::forget(reinterpret_cast<void*>(addr));
    if (!sc.texts.empty()) logf("music titles: %s freed: %zu title state(s) dropped", gui, sc.texts.size());
    sc = Screen{};
}

void on_screen(Screen& sc, Obj* cm, const char* gui, const Kind& kd) {
    if (!sc.active && kd.diag) logf("music titles: %s diag: on screen (agent drawn, its main control visible)", gui);
    sc.active = true;
    void* det = kd.detail ? A()->ui_find_cached(cm, kd.detail) : nullptr;
    void* dtext = det ? A()->ui_find_child(det, kd.title, 2) : nullptr;
    const std::string dmsg = dtext ? str(call_obj(static_cast<Obj*>(dtext), "get_Message")) : std::string();
    void* item = A()->ui_find_cached(cm, kd.item);
    Obj* list = item ? call_obj(static_cast<Obj*>(item), "get_Parent") : nullptr;
    const int sel = list && m_list_index ? i32_of(sel_method(list), list) : -1;
    const bool all = sel != sc.sel || dmsg != sc.detail || g_frame - sc.rows_at >= kRowsEvery;
    if (dtext) drive(sc, gui, dtext, nullptr, true, &dmsg, dmsg != sc.detail ? 1 : kRowsEvery);
    if (kd.diag && sel != sc.diag_sel) {
        sc.diag_sel = sel;
        logf("music titles: %s diag: %s %s, its SelectedIndex %d", gui, list ? type_name(list).c_str() : "no list", list ? name_of(list).c_str() : "", sel);
    }
    if (!list) return;
    if (!all) {   // between passes: the focused row only, while it moves or is measured
        if (sc.focus_ordinal < 0) return;
        Obj* row = call_obj(list, "get_Child");
        for (int k = 0; row && k < sc.focus_ordinal; ++k) row = call_obj(row, "get_Next");
        if (void* t = title_of(row, kd)) {
            const int st = namescroll::state_of(t);
            if (st == 4 || st == 1) drive(sc, gui, t, row, true, nullptr, 1, !kd.by_index);
        }
        return;
    }
    sc.sel = sel;
    sc.detail = dmsg;
    sc.rows_at = g_frame;
    // every row: its title and list index (visible rows: in service), then which one has the focus
    struct R { Obj* row; void* text; int ordinal; bool visible; std::string msg; int li; const char* why; };   // visible: in service
    const int count = kd.by_index ? list_count_of(list) : -1;
    std::vector<R> rs;
    std::vector<musicrows::Row> in_service;
    std::vector<size_t> service_of;   // in_service index -> rs index
    int ordinal = 0;
    for (Obj* row = call_obj(list, "get_Child"); row && ordinal < kMaxRows; row = call_obj(row, "get_Next"), ++ordinal) {
        void* t = title_of(row, kd);
        if (!t) {
            if (kd.diag) diag_row(sc, gui, ordinal, row, nullptr, m_list_index ? i32_of(m_list_index, row) : -1, false, false, "no title text in it");
            continue;
        }
        const int li = m_list_index ? i32_of(m_list_index, row) : -1;
        R r{ row, t, ordinal, false, {}, li, "" };
        if (kd.by_index) {   // the game's own test: ListIndex below the list's count, a title written
            r.msg = str(call_obj(static_cast<Obj*>(t), "get_Message"));
            // run 3 (29/11): ScrollGrid.get_ItemCount is not the record count (2 on a 491-song grid); the game hides a pooled row
            // past the list itself (SelectItem Visible 0, its old title kept): ListIndex >= 0, the row Visible, a title written
            bool rv_ok = false;
            const bool row_visible = call_bool(row, "get_Visible", {}, &rv_ok) && rv_ok;
            // run 4: the setting list's last row, its song removed, keeps Visible 1 and its old title under the "no song" panel
            // (ActualVisible 0): a row is shown only when it is ActualVisible too
            const bool row_shown = row_visible && shown(row);
            r.visible = li >= 0 && row_shown && !r.msg.empty();
            r.why = li < 0 ? "ListIndex < 0" : !row_visible ? "the game hides the row (SelectItem Visible 0)"
                  : !row_shown ? "the row is not shown (ActualVisible 0)" : "no title written";
            (void)count;
        } else {
            r.visible = shown(static_cast<Obj*>(t));
            r.why = "its title text not ActualVisible";
            if (r.visible) r.msg = str(call_obj(static_cast<Obj*>(t), "get_Message"));
        }
        if (r.visible) {
            in_service.push_back({ r.msg, li });
            service_of.push_back(rs.size());
        }
        rs.push_back(std::move(r));
    }
    bool mismatch = false;
    const int f = musicrows::focus(in_service, sel, dmsg, &mismatch);
    const int focus_rs = f >= 0 ? static_cast<int>(service_of[static_cast<size_t>(f)]) : -1;
    sc.focus_ordinal = focus_rs >= 0 ? rs[static_cast<size_t>(focus_rs)].ordinal : -1;
    if (!sc.focus_logged && focus_rs >= 0) {
        sc.focus_logged = true;
        logf("music titles: %s: focus on %s (SelectedIndex %d, its ListIndex %d), the screen's title \"%s\"", gui,
             name_of(rs[static_cast<size_t>(focus_rs)].row).c_str(), sel, in_service[static_cast<size_t>(f)].list_index, dmsg.c_str());
    }
    if (mismatch && !sc.mismatch_logged) {
        sc.mismatch_logged = true;
        logf("music titles: %s: SelectedIndex %d names another row than the screen's title \"%s\": the row showing that title is taken", gui, sel, dmsg.c_str());
    }
    for (size_t i = 0; i < rs.size(); ++i) {
        const R& r = rs[i];
        if (!r.visible) {   // out of service: put back if it was changed (the name scroller sees it hidden), never shown
            if (sc.texts.count(reinterpret_cast<uintptr_t>(r.text))) {   // it was changed: back as the game has it, never driven
                namescroll::release(r.text);
                logf("music titles: %s %s: put back as the game has it (out of service: %s)", gui, name_of(r.row).c_str(), r.why);
                sc.texts.erase(reinterpret_cast<uintptr_t>(r.text));
            }
            continue;
        }
        drive(sc, gui, r.text, r.row, static_cast<int>(i) == focus_rs, &r.msg, 1, !kd.by_index);
    }
    if (kd.diag)
        for (size_t i = 0; i < rs.size(); ++i)
            diag_row(sc, gui, rs[i].ordinal, rs[i].row, rs[i].text, rs[i].li, rs[i].visible, static_cast<int>(i) == focus_rs, rs[i].why);
}

}  // namespace

void frame() {
    ++g_frame;
    const SF6CoreAPI* a = A();
    if (!a || !ui::client() || !SF6CORE_HAS(a, ui_agents) || !SF6CORE_HAS(a, ui_find_cached) || !SF6CORE_HAS(a, ui_find_child) ||
        !SF6CORE_HAS(a, ui_registry_gen))
        return;
    namescroll::tick();
    try {
        if (!g_init) init();
        classify();
        for (const auto& [name, kind] : g_music) {
            const Kind& kd = kKinds[kind];
            void* buf[kAgents] = {};
            const uint32_t n = a->ui_agents(name.c_str(), buf, kAgents);
            for (uint32_t i = 0; i < kAgents; ++i) {
                const std::string key = name + "#" + std::to_string(i);
                auto it = g_screens.find(key);
                if (i >= n) { if (it != g_screens.end()) { gone(it->second, name.c_str()); g_screens.erase(it); } continue; }
                Screen& sc = g_screens[key];
                if (!sc.active && (g_frame % kIdlePoll) != 0) continue;
                Obj* agent = static_cast<Obj*>(buf[i]);
                Obj* cm = call_obj(agent, "get_ControlMain");
                const bool on = cm && drawn(agent) && shown(cm);
                if (on) on_screen(sc, cm, name.c_str(), kd);
                else if (sc.active) close(sc, cm, name.c_str(), kd);
            }
        }
    } catch (...) {
        static bool once = false;
        if (!once) { once = true; logf("music titles: EXCEPTION in a frame"); }
    }
}

}  // namespace slots::musictitles
