// SF6 Slots — the battle HUDs of reframework\ui_mods (the loader's ui_slots.hpp tells them from packs of options) as entries of the
// game's own list of HUDs, Battle HUD Design (Wael 30/12: the CvS2 HUD "selectable in the list of HUDs everywhere the game has it").
//
// The game (read 30/12): every list of HUDs (Options, Battle Settings > Other, the first boot's settings) is the table
// app.TableDataManager.BattleHudDataUserDataDict, ordered by SortIndex, less what the player does not own (a record given by default
// is owned). The choice is the option 0x73, whose value is the record's ManageId; app.HudVariantManager._CurrentManageId follows it,
// and says which prefabs a fight is loaded with (a HUD's own are asked again at each fight: their files too). The thumbnails are a
// catalogue, app.HudVariantPreviewThumbnailCatalogUserDataHolder: ManageId -> two prefabs that each name a picture.
//
// The fighters' portraits are one file each for every HUD, asked for through FighterTextureManager.GetBattleHudFaceTruelyTex (a prefab).
//
// Here, for each HUD the loader found (its registry's "huds"), data only:
//   - a record of its own, a copy of the default HUD's (so: owned) with an id of ours and texts of ours (the core's text_new);
//   - its two thumbnails (the loader's prefabs), else those of the HUD it stands in for.
// While the option holds our id, _CurrentManageId is put on the game's HUD the mod's files stand in for ("base"), so that the game
// loads that one's prefabs as it does for its own, and the loader serves the mod's files in their place (SF6UISlots_Hud). Every other
// value: the loader serves the game's own.
//
// The portraits come from the loader's prefabs, given in answer to that method while a fight shows our HUD (ui_slots.hpp, hud_face).
// The announcements (Round 1, Fight, K.O...) are screens the game makes at boot and keeps: their objects are given the loader's screen
// (via.gui.GUI.set_Asset) when the HUD in use changes, then the game's own again (keep_screens).
// Where the game applies no HUD design (Special Matches, Avatar Battles, World Tour: HudVariantManager.IsCanApplyHudVariant when a
// fight's HUD is asked for), nothing of ours is served either.
//
// The choice is ours to keep (settings.json "hud_choice"): the game's save and Capcom's servers only ever see the default HUD, id 1,
// in place of an id only this PC knows. So the option's value is changed for the time of OptionManager.SaveValueData (which copies the
// values out) and of the match report (CallFighterApiFlow.Kpi), and put on our id again after the game has loaded its options. A HUD
// mod removed: the game's default HUD. Never chosen by itself.
#include "slots.hpp"
#include "slots_ui.hpp"
#include "codecheck_rt.hpp"
#include "hud_mods.hpp"
#include "ui_packs_logic.hpp"

#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace slots::hudmods {
namespace {

constexpr int32_t kOption = 0x73;            // app.Option.ValueType, "Battle HUD Design"
constexpr uint32_t kFirstId = 9001;          // our ManageIds: 9001, 9002... (the game's: 1..7)
constexpr uint32_t kDefaultId = 1;
constexpr int kTableEvery = 60;              // frames between two looks at the tables (the game may load them again)
constexpr const char* kRegistry = "reframework/data/SF6_UISlots_Data/registry.json";
constexpr const char* kCodecheckCache = "reframework/data/SF6_CostumeSlots_data/codecheck_hud.txt";

struct Hud {
    std::string key, name, small_pfb, large_pfb;
    uint32_t id = 0, base = kDefaultId;
    Obj* record = nullptr;                   // ours, kept for the process
    Obj* thumb = nullptr;
    std::vector<std::string> screens;        // the announcements it has a screen of its own for: "ui30201"
    std::map<uint32_t, Obj*> faces;          // fighter * 2 + side -> the prefab of its portrait (nullptr: not made yet), g_serve_mx
};
std::vector<Hud> g_huds;                     // fixed once read (the hooks only read it)
std::atomic<bool> g_ready{ false };          // g_huds is read and its records are in the table

using HudFn = int (*)(const char*);
HudFn f_hud = nullptr;

Method* m_unit = nullptr;                    // app.OptionManager.GetOptionValueUnit(ValueType)
Method* m_save = nullptr;                    // app.OptionManager.SaveValueData(ref, bool)
Method* m_load = nullptr;                    // app.OptionManager.LoadValueData(ref)
Method* m_face = nullptr;                    // app.FighterTextureManager.GetBattleHudFaceTruelyTex(fighter, side)
Method* m_request = nullptr;                 // app.HudVariantManager.DoOnRequestLoadHud(battle type): a fight's HUD is asked for
Method* m_can_apply = nullptr;               // app.HudVariantManager.IsCanApplyHudVariant()
Method* m_event = nullptr;                   // app.Option.UpdatedOptionValueEvent(ValueType, Int32, ..), static: a value changes on a row
Method* m_kpi = nullptr;                     // app.UIFlowMatchingSetting.CallFighterApiFlow.Kpi
codecheck::Batch g_check;
bool g_init = false, g_off = false, g_check_started = false, g_hooked = false;

std::atomic<bool> g_restore{ true };         // the game has (re)loaded its options: our choice is to be put on the option again
std::atomic<int64_t> g_saved{ -1 };          // the option's value at the last save, -1: none since
std::string g_choice;                        // settings.json's "hud_choice", as last read or written
std::mutex g_serve_mx;
std::string g_served = "\x01";               // the key last given to the loader (g_serve_mx: the option's event comes from any thread)
const Hud* g_active = nullptr;               // the HUD served now (g_serve_mx)
std::atomic<bool> g_no_design{ false };      // the last HUD asked for was one the game gives no design
int g_table_wait = 0;
std::atomic<bool> g_screens{ false };        // the HUD in use has changed: the announcements' screens are to be looked at

Hud* by_id(int64_t id) {
    for (auto& h : g_huds) if (h.id == static_cast<uint32_t>(id) && id > 0) return &h;
    return nullptr;
}

// The option's value, in place (nullptr: not there). Any thread: a read of the game's own objects.
Obj* option_unit() {
    Obj* om = reinterpret_cast<Obj*>(api().get_managed_singleton("app.OptionManager"));
    return om && m_unit ? call_obj(m_unit, om, { arg_i32(kOption) }) : nullptr;
}
int32_t* option_value() {
    Obj* unit = option_unit();
    Obj* data = unit ? get_obj(unit, "ValueData") : nullptr;
    return data ? static_cast<int32_t*>(field_ptr(data, "Value")) : nullptr;
}

// ---- what the loader serves, and the game's HUD under it ----
Obj* variant_manager() {
    Obj* gm = reinterpret_cast<Obj*>(api().get_managed_singleton("app.GuiManager"));
    return gm ? get_obj(gm, "<HudVariant>k__BackingField") : nullptr;
}
void follow(int32_t value) {
    const Hud* h = by_id(value);
    Obj* hv = h ? variant_manager() : nullptr;
    uint32_t cur = 0;
    if (hv && get_u32(hv, "_CurrentManageId", cur) && cur != h->base) set_u32(hv, "_CurrentManageId", h->base);
    const bool none = h && g_no_design.load();
    const std::string key = h && !none ? h->key : std::string();
    std::lock_guard<std::mutex> lk(g_serve_mx);
    if (key == g_served) return;
    const int n = f_hud(key.c_str());
    logf("battle HUDs: %s (%d file(s) served)", none ? "none here, the game applies no HUD design" : h ? h->name.c_str() : "the game's own", n);
    g_active = key.empty() ? nullptr : h;
    g_served = key;
    g_screens = true;
}
// ---- the game's save and the match report: the default HUD in place of ours ----
struct Swap { int32_t* at = nullptr; int32_t was = 0; int depth = 0; bool save = false; };
thread_local Swap tl_swap;
void swap_in() {
    if (tl_swap.depth++ > 0) return;
    int32_t* v = option_value();
    if (!v) return;
    if (by_id(*v)) { tl_swap.at = v; tl_swap.was = *v; *v = static_cast<int32_t>(kDefaultId); }
}
void swap_out() {
    if (tl_swap.depth == 0 || --tl_swap.depth > 0) return;
    if (tl_swap.at) {
        *tl_swap.at = tl_swap.was;
        // the save also noted the value as the one a cancel goes back to, and gave it to the HUD manager
        int32_t prev = 0;
        Obj* unit = option_unit();
        if (unit && get_i32(unit, "<PrevValue>k__BackingField", prev) && prev == static_cast<int32_t>(kDefaultId) && tl_swap.save)
            set_i32(unit, "<PrevValue>k__BackingField", tl_swap.was);
        follow(tl_swap.was);
    }
    tl_swap = Swap{};
}
int pre_save(int, void**, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (!g_ready.load(std::memory_order_acquire)) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    try {
        // what the player leaves the option on is the choice (not before ours is back on it: the game's value would erase it)
        if (tl_swap.depth == 0 && !g_restore.load()) if (int32_t* v = option_value()) g_saved = *v;
        swap_in();
        tl_swap.save = true;
    } catch (...) {}
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
void post_swap(void**, REFrameworkTypeDefinitionHandle, unsigned long long) {
    try { swap_out(); } catch (...) {}
}
int pre_kpi(int, void**, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (!g_ready.load(std::memory_order_acquire)) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    try { swap_in(); } catch (...) {}
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
// The option's event: followed there and then. Battle HUD Settings shows the HUD behind its rows and asks for its files in the same
// frame (seen 30/12: a portrait of the game's own left on the CvS2 HUD when the change waited for the next frame).
struct Event { bool ours = false; int32_t value = 0; };
thread_local Event tl_event;
int pre_event(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    tl_event = Event{};
    if (argc >= 3 && g_ready.load(std::memory_order_acquire) && static_cast<int32_t>(reinterpret_cast<uintptr_t>(argv[1])) == kOption) {
        tl_event.ours = true;
        tl_event.value = static_cast<int32_t>(reinterpret_cast<uintptr_t>(argv[2]));
    }
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
void post_event(void**, REFrameworkTypeDefinitionHandle, unsigned long long) {
    const Event e = tl_event;
    tl_event = Event{};
    try { if (e.ours) { g_no_design = false; follow(e.value); } } catch (...) {}
}
// A fight's HUD is asked for: with or without a design, then its files
int pre_request(int, void**, REFrameworkTypeDefinitionHandle*, unsigned long long) { return REFRAMEWORK_HOOK_CALL_ORIGINAL; }
void post_request(void**, REFrameworkTypeDefinitionHandle, unsigned long long) {
    if (!g_ready.load(std::memory_order_acquire)) return;
    try {
        Obj* hv = variant_manager();
        const Ret r = call(m_can_apply, hv);
        if (!hv || r.exception_thrown) return;
        g_no_design = (r.dword & 0xFF) == 0;
        if (int32_t* v = option_value()) follow(*v);
    } catch (...) {}
}
// A portrait is asked for: our HUD's
Obj* new_prefab(const std::string& path);
thread_local int64_t tl_face = -1;
int pre_face(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    tl_face = -1;
    if (argc >= 4 && g_ready.load(std::memory_order_acquire)) {
        const uint32_t fighter = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(argv[2])), side = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(argv[3]));
        if (side < 2 && fighter < 1000) tl_face = fighter * 2 + side;
    }
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
void post_face(void** ret, REFrameworkTypeDefinitionHandle, unsigned long long) {
    const int64_t k = tl_face;
    tl_face = -1;
    if (k < 0 || !ret) return;
    try {
        std::lock_guard<std::mutex> lk(g_serve_mx);
        if (!g_active) return;
        Hud* h = by_id(g_active->id);
        auto it = h->faces.find(static_cast<uint32_t>(k));
        if (it == h->faces.end()) return;                    // a fighter the mod has no portrait of: the game's
        if (!it->second) {
            char face[16];
            snprintf(face, sizeof face, "%03d_%d", static_cast<int>(k / 2), static_cast<int>(k % 2) + 1);
            it->second = new_prefab("_uislots/" + h->key + "/face_" + face + ".pfb");
            if (!it->second) { logf("battle HUDs: the portrait %s could not be made", face); h->faces.erase(it); return; }
        }
        *ret = it->second;
    } catch (...) {}
}
int pre_load(int, void**, REFrameworkTypeDefinitionHandle*, unsigned long long) { return REFRAMEWORK_HOOK_CALL_ORIGINAL; }
void post_load(void**, REFrameworkTypeDefinitionHandle, unsigned long long) { g_restore = true; }

// ---- start ----
void read_registry() {
    std::string text = read_file(kRegistry);
    Json j;
    if (!json_parse(uipacks::strip_bom(text), j) || j.kind != Json::Object) return;
    const Json* huds = j.get("huds");
    if (!huds || huds->kind != Json::Array) return;
    for (const Json& e : huds->arr) {
        if (e.kind != Json::Object) continue;
        Hud h;
        h.key = uipacks::str_of(e, "key");
        h.name = uipacks::str_of(e, "name");
        h.small_pfb = uipacks::str_of(e, "small");
        h.large_pfb = uipacks::str_of(e, "large");
        if (const Json* f = e.get("faces"); f && f->kind == Json::Array)
            for (const Json& x : f->arr)
                if (x.kind == Json::String && x.s.size() == 5) h.faces[static_cast<uint32_t>(atoi(x.s.c_str()) * 2 + (x.s[4] == '2'))] = nullptr;
        if (const Json* f = e.get("screens"); f && f->kind == Json::Array)
            for (const Json& x : f->arr) if (x.kind == Json::String && !x.s.empty()) h.screens.push_back(x.s);
        if (const Json* b = e.get("base")) h.base = static_cast<uint32_t>(b->as_int(kDefaultId));
        if (h.key.empty() || h.name.empty()) continue;
        h.id = kFirstId + static_cast<uint32_t>(g_huds.size());
        g_huds.push_back(std::move(h));
    }
}
bool init() {
    if (g_init) return !g_off;
    g_init = true;
    read_registry();
    if (g_huds.empty()) { g_off = true; return false; }          // no HUD mod: not a hook, not a look, ever
    if (HMODULE h = GetModuleHandleW(L"amd_ags_x64.dll")) f_hud = reinterpret_cast<HudFn>(GetProcAddress(h, "SF6UISlots_Hud"));
    auto* tdb = api().tdb();
    if (TD* om = tdb->find_type("app.OptionManager")) {
        m_unit = method_of(om, "GetOptionValueUnit", 1);
        m_save = method_of(om, "SaveValueData", 2);
        m_load = method_of(om, "LoadValueData", 1);
    }
    if (TD* opt = tdb->find_type("app.Option")) m_event = method_of(opt, "UpdatedOptionValueEvent");
    if (TD* v = tdb->find_type("app.HudVariantManager")) {
        m_request = method_of(v, "DoOnRequestLoadHud", 1);
        m_can_apply = method_of(v, "IsCanApplyHudVariant", 0);
    }
    if (TD* f = tdb->find_type("app.FighterTextureManager")) m_face = method_of(f, "GetBattleHudFaceTruelyTex", 2);
    if (TD* k = tdb->find_type("app.UIFlowMatchingSetting.CallFighterApiFlow")) m_kpi = method_of(k, "Kpi");
    const SF6CoreAPI* a = ui::core();
    const bool texts = a && ui::client() && SF6CORE_HAS(a, text_new) && SF6CORE_HAS(a, obj_set_guid);
    if (!f_hud || !m_unit || !m_save || !m_load || !m_kpi || !m_event || !m_request || !m_can_apply || !m_face || !texts) {
        logf("battle HUDs: %zu mod(s) found, not offered: loader %d, option %d, save %d, load %d, report %d, event %d, a fight's HUD %d %d, portraits %d, texts %d (0: missing)", g_huds.size(),
             f_hud != nullptr, m_unit != nullptr, m_save != nullptr, m_load != nullptr, m_kpi != nullptr, m_event != nullptr, m_request != nullptr, m_can_apply != nullptr, m_face != nullptr, texts);
        g_off = true;
        return false;
    }
    g_choice = costumes::hud_choice();
    for (auto& h : g_huds)
        logf("battle HUDs: \"%s\" (%s) is entry %u, on the game's HUD %u%s", h.name.c_str(), h.key.c_str(), h.id, h.base, h.key == g_choice ? ", the chosen one" : "");
    return true;
}
// The hooks first: without them our id would reach the save and the servers, so no entry is offered
bool hooks() {
    if (g_hooked) return true;
    if (!g_check_started) {
        g_check_started = true;
        g_check.add(m_save, "app.OptionManager.SaveValueData(ref, bool)");
        g_check.add(m_load, "app.OptionManager.LoadValueData(ref)");
        g_check.add(m_kpi, "app.UIFlowMatchingSetting.CallFighterApiFlow.Kpi()");
        g_check.add(m_event, "app.Option.UpdatedOptionValueEvent()");
        g_check.add(m_request, "app.HudVariantManager.DoOnRequestLoadHud()");
        g_check.add(m_face, "app.FighterTextureManager.GetBattleHudFaceTruelyTex()");
        g_check.start(kCodecheckCache, "battle HUDs");
    }
    if (!g_check.done()) return false;
    g_check.log_summary();
    bool ok = !g_check.failed();
    for (size_t i = 0; ok && i < g_check.size(); ++i)
        if (!g_check.unique(i)) { logf("hook %s: REFUSED (R18): its code is shared", g_check.entry(i).label.c_str()); ok = false; }
    if (ok) {
        const bool s = m_save->add_hook(pre_save, post_swap, false) != 0;
        const bool l = m_load->add_hook(pre_load, post_load, false) != 0;
        const bool k = m_kpi->add_hook(pre_kpi, post_swap, false) != 0;
        const bool e = m_event->add_hook(pre_event, post_event, false) != 0;
        const bool q = m_request->add_hook(pre_request, post_request, false) != 0;
        const bool f = m_face->add_hook(pre_face, post_face, false) != 0;
        logf("battle HUDs: hooks: save %d, load %d, report %d, event %d, a fight's HUD %d, portraits %d", s, l, k, e, q, f);
        ok = s && l && k;
    }
    if (!ok) { logf("battle HUDs: not offered (the game's save and report could not be kept clear of them)"); g_off = true; }
    g_hooked = ok;
    return ok;
}

// ---- the table ----
bool own_text(Obj* rec, const char* field, const std::string& text) {
    Obj* msg = get_obj(rec, field);
    Obj* mine = msg ? ui::clone(msg) : nullptr;
    if (!mine) return false;
    uint8_t guid[16]{};
    const SF6CoreAPI* a = ui::core();
    const bool ok = a->text_new(ui::client(), text.c_str(), guid) == SF6CORE_OK && a->obj_set_guid(ui::client(), mine, "GUID", guid) == SF6CORE_OK &&
                    ui::set_ref(rec, field, mine);
    mine->release();
    return ok;
}
bool make_record(Hud& h, Obj* first, int order) {
    Obj* r = ui::clone(first);
    if (!r) return false;
    if (!ui::set_i64(r, "id", h.id) || !ui::set_i64(r, "ManageId", h.id) || !ui::set_i64(r, "SortIndex", 1000 + order) ||
        !own_text(r, "SeriesMessage", h.name) || !own_text(r, "SeriesShortMessage", h.name)) {
        r->release();
        return false;
    }
    h.record = r;
    return true;
}
// Every HUD's record in the table. False: the table is not there yet (or not as expected).
bool put_records() {
    Obj* tdm = reinterpret_cast<Obj*>(api().get_managed_singleton("app.TableDataManager"));
    Obj* dict = tdm ? get_obj(tdm, "BattleHudDataUserDataDict") : nullptr;
    if (!dict) return false;
    bool ok = false;
    if (!ui::dict_contains(dict, kDefaultId, &ok) || !ok) return false;
    Obj* holder = call_obj(dict, "get_Item", { arg_i32(static_cast<int32_t>(kDefaultId)) });
    Obj* first = holder ? get_obj(holder, "RecordData") : nullptr;
    if (!first) return false;
    int order = 0;
    for (auto& h : g_huds) {
        ++order;
        if (ui::dict_contains(dict, h.id, &ok) || !ok) continue;
        if (!h.record && !make_record(h, first, order)) { logf("battle HUDs: \"%s\": no record could be made", h.name.c_str()); return false; }
        Obj* mine = ui::clone(holder);
        const bool in = mine && ui::set_ref(mine, "RecordData", h.record) && ui::dict_add(dict, h.id, mine);
        if (mine) mine->release();
        logf("battle HUDs: \"%s\" %s the game's list", h.name.c_str(), in ? "added to" : "NOT added to");
        if (!in) return false;
    }
    return true;
}

// ---- the thumbnails ----
Obj* new_prefab(const std::string& path) {
    static TD* t = api().tdb()->find_type("app.global.ResourcePrefab");
    Obj* p = t ? t->create_instance(0) : nullptr;
    if (!p) return nullptr;
    p->add_ref();
    static Method* ctor = method_of(t, ".ctor", 0);
    if (ctor) call(ctor, p);
    Obj* s = new_string(path);
    if (!s || call(p, "set_Path", { arg_obj(s) }).exception_thrown) { p->release(); return nullptr; }
    return p;
}
int index_of(Obj* list, uint32_t id) {
    for (int i = 0, n = list_count(list); i < n; ++i) {
        uint32_t v = 0;
        if (get_u32(list_item(list, i), "ManageId", v) && v == id) return i;
    }
    return -1;
}
void put_thumbs() {
    static TD* t = api().tdb()->find_type("app.HudVariantPreviewThumbnailCatalogUserDataHolder");
    static API::Field* f = t ? field_of(t, "Instance") : nullptr;
    void* raw = f ? f->get_data_raw(nullptr, false) : nullptr;
    Obj* inst = raw ? *reinterpret_cast<Obj**>(raw) : nullptr;
    if (!alive(inst)) return;
    Obj* holders = get_obj(inst, "UserDataHolderList");
    Obj* holder = list_count(holders) > 0 ? list_item(holders, 0) : nullptr;
    Obj* data = holder ? get_obj(holder, "Data") : nullptr;
    Obj* lists[2] = { data ? get_obj(data, "DataList") : nullptr, get_obj(inst, "ElementList") };
    if (!lists[0]) return;
    for (auto& h : g_huds) {
        if (!h.thumb) {
            const int at = index_of(lists[0], h.base);
            Obj* e = at >= 0 ? ui::clone(list_item(lists[0], at)) : nullptr;
            if (!e) continue;
            ui::set_i64(e, "ManageId", h.id);
            if (!h.small_pfb.empty() && !h.large_pfb.empty()) {
                Obj* s = new_prefab(h.small_pfb);
                Obj* l = new_prefab(h.large_pfb);
                const bool ok = s && l && ui::set_ref(e, "ThumbnailSmallTexture", s) && ui::set_ref(e, "ThumbnailLargeTexture", l);
                if (!ok) logf("battle HUDs: \"%s\": its own thumbnails could not be made", h.name.c_str());
                if (s) s->release();
                if (l) l->release();
            }
            h.thumb = e;
        }
        for (Obj* l : lists)
            if (l && list_count(l) > 0 && index_of(l, h.id) < 0) logf("battle HUDs: \"%s\": thumbnail %s", h.name.c_str(), ui::list_add(l, h.thumb) ? "added" : "NOT added");
    }
}

// ---- the option ----
void follow_option() {
    int32_t* v = option_value();
    if (!v || !variant_manager()) return;
    if (g_restore.exchange(false)) {
        g_saved = -1;
        for (auto& h : g_huds)
            if (h.key == g_choice && *v != static_cast<int32_t>(h.id)) {
                logf("battle HUDs: \"%s\" put back on the option (the game's save holds %d)", h.name.c_str(), *v);
                *v = static_cast<int32_t>(h.id);
                if (Obj* unit = option_unit()) set_i32(unit, "<PrevValue>k__BackingField", *v);
            }
    }
    follow(*v);                              // (the event has done it already, but at the start and after a load)
    // written once the game has saved its options (a choice taken back before that is no choice)
    const int64_t saved = g_saved.exchange(-1);
    if (saved < 0) return;
    const Hud* s = by_id(saved);
    const std::string choice = s ? s->key : std::string();
    if (choice != g_choice) { g_choice = choice; costumes::set_hud_choice(choice); }
}

// ---- the announcements ----
// An object of the game's (a via.gui.GUI and its app.UIAgent) shows another screen: set_Asset builds the new one within a frame or
// two, shown whatever the old one was; the agent keeps the old one's main panel (ControlMain, the only link to it). So the object is
// not drawn until the new panel is there, given the old one's pattern and hidden state, and linked in its place. Only while the
// announcement is hidden. The objects are found again in the scene each time (none is kept), the screens' holders are kept.
constexpr int kScreensEvery = 30;            // frames between two looks while one is still to be changed (on screen, or not made yet)
constexpr int kLinkFrames = 600;             // a new screen not there after 10 s: drawn again as it is, never left hidden
std::map<std::string, Obj*> g_screen_holders;   // the screen's path, lower case, without ".gui" -> its holder, the game's own ones too
std::map<uintptr_t, int> g_linking;          // a game object (its address, only compared) whose new screen is not linked yet -> frames waited
bool g_screens_open = false;                 // some are still to be changed
int g_screens_wait = 0;

std::string low(std::string s) { for (auto& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32); return s; }
Obj* screen_holder(const std::string& path) {
    auto it = g_screen_holders.find(path);
    if (it != g_screen_holders.end()) return it->second;
    auto* rm = api().resource_manager();
    auto* res = rm ? rm->create_resource("via.gui.GUIResource", (path + ".gui").c_str()) : nullptr;
    auto fn = api().sdk()->resource->create_holder;
    Obj* h = nullptr;
    if (res && fn) {
        res->add_ref();
        h = reinterpret_cast<Obj*>(fn(reinterpret_cast<REFrameworkResourceHandle>(res), "via.gui.GUIResourceHolder"));
        if (h) h->add_ref();
    }
    if (!h) logf("battle HUDs: the screen %s could not be loaded", path.c_str());
    return g_screen_holders[path] = h;
}
void keep_screens() {
    static const bool any = std::any_of(g_huds.begin(), g_huds.end(), [](const Hud& h) { return !h.screens.empty(); });
    if (!any) return;
    if (g_screens.exchange(false)) { g_screens_open = true; g_screens_wait = 0; }
    if (g_linking.empty() && (!g_screens_open || --g_screens_wait > 0)) return;
    g_screens_wait = kScreensEvery;
    const Hud* h = nullptr;
    { std::lock_guard<std::mutex> lk(g_serve_mx); h = g_active; }
    static TD* t_gui = api().tdb()->find_type("via.gui.GUI");
    static Obj* t_agent = api().typeof("app.UIAgent");
    static const std::string root = "product/gui/es/ui30200/";
    Obj* guis = find_components(t_gui);
    if (!guis || !t_agent) return;
    bool waiting = h != nullptr;                             // (until one of them is found: the game makes them after its first screens)
    int done = 0;
    bool found = false;
    std::map<uintptr_t, int> linking;
    const int n = static_cast<int>(call(guis, "get_Length").dword);
    for (int i = 0; i < n; ++i) {
        Obj* gui = call_obj(guis, "GetValue(System.Int32)", { arg_i32(i) });
        if (!alive(gui)) continue;
        Obj* go = call_obj(gui, "get_GameObject");
        const uintptr_t who = reinterpret_cast<uintptr_t>(go);
        const auto l = g_linking.find(who);
        const bool pending = go && l != g_linking.end();
        const std::string path = low(str(call_obj(gui, "get_AssetPath")));
        auto wait = [&] {                                    // its new screen is not there yet: kept hidden, looked at again next frame
            if (l->second < kLinkFrames) { linking[who] = l->second + 1; call(go, "set_DrawSelf", { arg_bool(false) }); }
            else { call(go, "set_DrawSelf", { arg_bool(true) }); logf("battle HUDs: the screen %s did not come", path.c_str()); }
        };
        if (pending && path.empty()) { found = true; waiting = false; wait(); continue; }   // while its file loads, it has no path at all
        const size_t slash = path.find_last_of('/');
        if (slash == std::string::npos || path.compare(slash + 1, 5, "ui302") != 0) continue;
        const std::string id = path.substr(slash + 1);
        const bool own = path.compare(0, 9, "_uislots/") == 0;
        if (!own && path != root + id + "/" + id) continue;
        Obj* agent = go ? call_obj(go, "getComponent(System.Type)", { arg_obj(t_agent) }) : nullptr;
        Obj* main = agent ? call_obj(agent, "get_ControlMain") : nullptr;
        if (!main) { if (pending) wait(); continue; }
        if (!found) { found = true; waiting = false; }
        if (pending) {                                       // its new screen: there?
            Obj* view = call_obj(gui, "get_View");
            Obj* panel = view ? call_obj(view, "get_Child") : nullptr;
            if (!panel || panel == main || !call_bool(gui, "get_Ready")) { wait(); continue; }
            const uint32_t pattern = call(main, "get_StatePattern").dword;
            call(panel, "set_StatePattern", { arg_i32(static_cast<int32_t>(pattern)) });
            call(panel, "set_ForceInvisible", { arg_bool(call_bool(main, "get_ForceInvisible")) });
            call(agent, "set_ControlMain", { arg_obj(panel) });
            call(go, "set_DrawSelf", { arg_bool(true) });
            ++done;
            main = panel;
        }
        const bool mine = h && std::find(h->screens.begin(), h->screens.end(), id) != h->screens.end();
        const std::string want = mine ? "_uislots/" + h->key + "/" + id : root + id + "/" + id;
        if (path == want) continue;
        if (!call_bool(main, "get_ForceInvisible")) { waiting = true; continue; }   // on screen: when it is hidden again
        if (!own && !g_screen_holders.count(path)) {         // the game's own, kept for the way back
            Obj* was = call_obj(gui, "get_Asset");
            if (!was) continue;
            was->add_ref();
            g_screen_holders[path] = was;
        }
        Obj* to = screen_holder(want);
        if (!to) continue;
        call(go, "set_DrawSelf", { arg_bool(false) });
        call(gui, "set_Asset", { arg_obj(to) });
        linking[who] = 0;
    }
    g_linking = std::move(linking);
    if (done) logf("battle HUDs: %d announcement screen(s) now %s", done, h ? h->name.c_str() : "the game's own");
    if (!waiting && g_linking.empty()) g_screens_open = false;
}

}  // namespace

void frame() {
    if (g_off || g_closing.load(std::memory_order_relaxed)) return;
    try {
        if (!init() || !hooks()) return;
        if (--g_table_wait <= 0) {
            g_table_wait = kTableEvery;
            if (put_records()) { put_thumbs(); g_ready.store(true, std::memory_order_release); }
        }
        if (g_ready.load(std::memory_order_relaxed)) { follow_option(); keep_screens(); }
    } catch (...) { logf("battle HUDs: EXCEPTION in its frame"); g_off = true; }
}

}  // namespace slots::hudmods
