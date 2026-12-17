// SF6 Slots — the voice mods of reframework\sound_mods as choices of the game's own Options > Language > Character-Specific
// Settings (Wael 15/12: "the badge on a fighter's card cycles EN / JP / C1 / C2 / ...; the selected mod's name at the bottom right
// of that screen; a newly installed voice mod is only added to the cycle, never selected by itself").
//
// The game (probe 15/12 on PC3, read-only): Options > Language > Voice Language (BH Cabinet Match/FG) (app.Option.ValueType.CharacterVoiceLanguage 640; 610 VoiceLanguage is the Avatar/Overworld row) is
// Japanese / English / Custom; Custom opens Character-Specific Settings, the flow app.UIFlowCharacterVoiceLanguage, a 4 x 8 grid of
// fighter cards (Param.FighterSelectSimple: mListPlayerType, the fighters by list index; mScrollGrid, its SelectedIndex and its
// items, via.gui.SelectItem with their ListIndex). Each card shows its fighter's language as a badge, EN or JP; Confirm on a card
// calls Param.ChangeLanguage(), which turns that fighter's entry of Param.ValueList (app.Option.SubOptionValue: Key the fighter,
// Value an app.sound.VoiceLanguage, Jpn 0 / Eng 1) to the other language. app.Option.GetCharacterVoiceLanguage(fighter) is the
// language the game plays for that fighter. The game asks for both languages' voice banks at each fighter pick and battle load
// (trace 15/12), and the language picks the lines at play time.
//
// Here: the loader serves a voice slot (a mod's voice of a fighter, its copies at private paths: sound_mods.hpp) in place of the
// game's banks while the slot is chosen (amd_ags_x64.dll's SF6VoiceSlots_Apply with the chosen keys). A choice is settings.json's
// "voice_choices" { "<fighter>": "<key>" }, and it is heard only while the game plays that fighter in the slot's language, under
// Custom (outside Custom the game does not use the grid: its choices sleep, as the game's own EN / JP do). So the slot's card holds
// the game's value of the slot's language (JP for a Japanese voice), and the badge says C1, C2...
//   - The cycle: Param.ChangeLanguage's pre-hook (its own method, after the R18 code check) sets the cursor's entry to the other
//     value of the one wanted, so that the game's own turn lands on it (the game's sample of that language plays, its badge is
//     drawn by its own update): EN -> JP -> C1 -> ... -> Cn -> EN. The post-hook checks the entry holds what was wanted, then the
//     choice is written (settings.json) and served (the loader). Not what was wanted: the entry put back, nothing changed (logged).
//   - The badge: the card's own text that tells EN from JP, found on the screen (the one text whose words differ between an EN
//     card and a JP card), its words set to "C<n>" on the slot's cards each frame (R1, the core), put back when the card leaves the
//     slot. None found (a picture badge): logged, the guide bar alone says it.
//   - The mod's name: the game's guide bar at the bottom of the screen, at its right end (Wael 15/12; the core's guide_entry_at side 1,
//     0.9.75; an older core: after the game's entries), a word alone, while the cursor's card
//     holds a slot: "C<n>: <name>".
// The served keys are worked out again at each step of the cycle, when the screen closes, at the start and each time the title
// is left (the game's settings may have changed: a change of Voice Language returns to the title).
#include "slots.hpp"
#include "slots_ui.hpp"
#include "codecheck_rt.hpp"
#include "voice_choice.hpp"
#include "../../common/outfit_display.hpp"

#include <algorithm>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace slots::voicechoice {
namespace {

constexpr int32_t kOptVoiceLanguage = 640;   // app.Option.ValueType.CharacterVoiceLanguage, the FG row (read in game 15/12: Custom = 2; 610 = the Avatar row)
constexpr int64_t kVoiceCustom = 2;          // its third value, Custom (Japanese, English, Custom: as the row lists them; logged)
constexpr int64_t kJpn = 0, kEng = 1;        // app.sound.VoiceLanguage
constexpr int32_t kGuideId = 7;              // our entry on the guide bar (music_volume.cpp has 0 and 1)
constexpr int kLookEvery = 15;               // frames between two looks for the screen while it is not up
constexpr int kGoneFrames = 10;              // no handle for that long: the screen is over
constexpr const char* kCodecheckCache = "reframework/data/SF6_CostumeSlots_data/codecheck_voice.txt";

struct Slot { std::string key, name; int fighter = -1; int64_t lang = kJpn; };

std::mutex g_mx;                             // g_slots, g_choice (the hooks and the frame both read them)
std::vector<Slot> g_slots;                   // the loader's voice choices, in its order
std::map<int, std::string> g_choice;         // fighter -> chosen slot key (settings.json "voice_choices")
bool g_listed = false;                       // the loader was asked for its list
std::string g_applied = "\x01";              // the keys last given to the loader ("\x01": never)

using ListFn = int (*)(char*, int);
using ApplyFn = int (*)(const char*);
ListFn f_list = nullptr;
ApplyFn f_apply = nullptr;

bool g_init = false;
TD* t_param = nullptr;                       // app.UIFlowCharacterVoiceLanguage.Param
Method* m_change = nullptr;                  // its ChangeLanguage()
Method* m_active = nullptr;                  // app.UIFlowManager.Active(handle)
Method* m_opt_get = nullptr;                 // app.Option.GetOptionValue(Int32), static
Method* m_chara_lang = nullptr;              // app.Option.GetCharacterVoiceLanguage(app.CHARA_ID), static
Method* m_sel_index = nullptr;               // app.UIPartsScrollGrid.get_SelectedIndex
Method* m_items = nullptr;                   // app.UIPartsScrollGrid.get_Items
Method* m_list_index = nullptr;              // via.gui.SelectItem.get_ListIndex

codecheck::Batch g_check;
bool g_check_started = false, g_hooks_done = false, g_hooked = false;

// ---- the screen (game thread) ----
bool g_up = false;
int g_gone = 0, g_look = 0;
std::vector<int64_t> g_seen_values;          // the entries' values last frame (a change the hook did not see is logged)
std::vector<uint32_t> g_seen_keys;
struct Badge { std::string path; bool found = false; };
Badge g_badge[2];                            // [0] the JP badge's text path in a card, [1] the EN badge's
bool g_badge_looked = false, g_tree_logged = false;
int g_badge_tries = 0;
struct Written { std::string original, ours; };
std::map<Obj*, Written> g_written;           // badge texts we wrote this visit: their words before, ours

// ---- the step of the cycle in progress (ChangeLanguage's pre -> post, same thread) ----
struct Step {
    bool on = false;
    Obj* entry = nullptr;                    // the cursor's SubOptionValue
    int fighter = -1;
    int64_t before = 0, wanted = 0;
    std::string key;                         // the slot it goes to ("": EN or JP, no slot)
    std::string from, to;                    // for the log
};
thread_local Step tl_step;

// ---- small readers ----
// An integer field of any width (an enum's underlying type), sign-extended
bool int_field(Obj* o, const char* name, int64_t& out) {
    if (!alive(o)) return false;
    API::Field* f = field_of(o->get_type_definition(), name);
    void* p = f ? f->get_data_raw(o, false) : nullptr;
    if (!p) return false;
    TD* t = f->get_type();
    uint32_t sz = 4;
    if (t) {
        TD* u = t->is_enum() ? t->get_underlying_type() : t;
        sz = u ? u->get_valuetype_size() : 4;
    }
    switch (sz) {
        case 1: out = *reinterpret_cast<int8_t*>(p); break;
        case 2: out = *reinterpret_cast<int16_t*>(p); break;
        case 8: out = *reinterpret_cast<int64_t*>(p); break;
        default: out = *reinterpret_cast<int32_t*>(p); break;
    }
    return true;
}
bool set_int_field(Obj* o, const char* name, int64_t v) {
    if (!alive(o)) return false;
    API::Field* f = field_of(o->get_type_definition(), name);
    void* p = f ? f->get_data_raw(o, false) : nullptr;
    if (!p) return false;
    TD* t = f->get_type();
    uint32_t sz = 4;
    if (t) {
        TD* u = t->is_enum() ? t->get_underlying_type() : t;
        sz = u ? u->get_valuetype_size() : 4;
    }
    switch (sz) {
        case 1: *reinterpret_cast<int8_t*>(p) = static_cast<int8_t>(v); break;
        case 2: *reinterpret_cast<int16_t*>(p) = static_cast<int16_t>(v); break;
        case 8: *reinterpret_cast<int64_t*>(p) = v; break;
        default: *reinterpret_cast<int32_t*>(p) = static_cast<int32_t>(v); break;
    }
    return true;
}
const char* lang_word(int64_t v) { return v == kJpn ? "JP" : v == kEng ? "EN" : "?"; }

void init() {
    if (g_init) return;
    g_init = true;
    auto* tdb = api().tdb();
    t_param = tdb->find_type("app.UIFlowCharacterVoiceLanguage.Param");
    m_change = t_param ? method_of(t_param, "ChangeLanguage", 0) : nullptr;
    if (TD* fm = tdb->find_type("app.UIFlowManager")) m_active = method_of(fm, "Active", 1);
    if (TD* opt = tdb->find_type("app.Option")) {
        m_opt_get = method_of(opt, "GetOptionValue(System.Int32)", 1);
        m_chara_lang = method_of(opt, "GetCharacterVoiceLanguage", 1);
    }
    if (TD* sg = tdb->find_type("app.UIPartsScrollGrid")) {
        m_sel_index = method_of(sg, "get_SelectedIndex", 0);
        m_items = method_of(sg, "get_Items", 0);
    }
    if (TD* si = tdb->find_type("via.gui.SelectItem")) m_list_index = method_of(si, "get_ListIndex", 0);
    // the entries are read and written in place: a class (the probe saw one object per entry); a value type would come back
    // as a copy (and its bytes are no object): then the game's own turn alone
    TD* sov = tdb->find_type("app.Option.SubOptionValue");
    if (!sov || sov->is_valuetype()) {
        logf("voice choices: app.Option.SubOptionValue %s (game update?): no voice mod in the cycle", sov ? "is a value type" : "not found");
        t_param = nullptr;
        m_change = nullptr;
    }
    if (!t_param || !m_change || !m_active)
        logf("voice choices: the game's Character-Specific Settings not found (game update?): no voice mod in its cycle");
    if (!m_opt_get || !m_chara_lang)
        logf("voice choices: the game's voice language readers not found (game update?): no voice mod is served");
    if (!m_sel_index || !m_items || !m_list_index)
        logf("voice choices: the fighter grid's members not found (game update?): no badge, no name on the guide bar");
}

// ---- the loader ----
bool loader() {
    if (f_list && f_apply) return true;
    if (HMODULE h = GetModuleHandleW(L"amd_ags_x64.dll")) {
        f_list = reinterpret_cast<ListFn>(GetProcAddress(h, "SF6VoiceSlots_List"));
        f_apply = reinterpret_cast<ApplyFn>(GetProcAddress(h, "SF6VoiceSlots_Apply"));
    }
    return f_list && f_apply;
}
// The loader's voice choices, once. False: none (no voice mod, or a loader without them)
bool read_slots() {
    if (g_listed) { std::lock_guard lk(g_mx); return !g_slots.empty(); }
    static int tries = 0;
    if (++tries > 1 && (g_frame % 60) != 0) return false;   // asked again once a second while the loader says it is not running
    if (!loader()) { g_listed = true; logf("voice choices: the loader has no SF6VoiceSlots_List (older loader, or the costumes-only one): none"); return false; }
    const int need = f_list(nullptr, 0);
    if (need < 0 && tries < 60 * 30) return false;                 // its stage slots not set up yet: again (up to ~30 s)
    g_listed = true;
    if (need <= 0) { logf("voice choices: none (no voice mod in reframework\\sound_mods)%s", need < 0 ? ", the loader's stage slots not running" : ""); return false; }
    std::string buf(static_cast<size_t>(need) + 1, '\0');
    const int n = f_list(buf.data(), static_cast<int>(buf.size()));
    if (n <= 0) return false;
    buf.resize(static_cast<size_t>(n));
    std::vector<Slot> slots;
    size_t at = 0;
    while (at < buf.size()) {
        size_t end = buf.find('\n', at);
        if (end == std::string::npos) end = buf.size();
        const std::string line = buf.substr(at, end - at);
        at = end + 1;
        std::vector<std::string> f;
        for (size_t k = 0, t; k <= line.size(); k = t + 1) {
            t = line.find('\t', k);
            if (t == std::string::npos) t = line.size();
            f.push_back(line.substr(k, t - k));
        }
        if (f.size() < 4 || f[0].empty()) continue;
        Slot s;
        s.key = f[0];
        s.fighter = atoi(f[1].c_str());
        s.lang = f[2] == "eng" ? kEng : kJpn;
        s.name = outfit_display_name(f[3]);       // without the archive's download suffix, as the Manager shows it
        slots.push_back(std::move(s));
    }
    // the choices: only a slot the loader has, of its own fighter (a mod removed since: its choice goes)
    std::map<int, std::string> choice;
    const Json saved = costumes::voice_choices();
    for (auto& [k, v] : saved.obj) {
        const int fighter = atoi(k.c_str());
        for (auto& s : slots)
            if (s.fighter == fighter && s.key == v.as_str()) { choice[fighter] = s.key; break; }
    }
    std::string list;
    for (auto& s : slots) list += (list.empty() ? "" : ", ") + s.key + " \"" + s.name + "\" (fighter " + std::to_string(s.fighter) + ", " + lang_word(s.lang) + ")";
    logf("voice choices: %zu from the loader: %s; %zu chosen in settings.json (%zu named there)", slots.size(), list.c_str(), choice.size(), saved.obj.size());
    std::lock_guard lk(g_mx);
    g_slots = std::move(slots);
    g_choice = std::move(choice);
    return !g_slots.empty();
}
// A fighter's slots, in the loader's order (C1, C2...)
std::vector<Slot> slots_of(int fighter) {
    std::vector<Slot> v;
    std::lock_guard lk(g_mx);
    for (auto& s : g_slots) if (s.fighter == fighter) v.push_back(s);
    return v;
}
std::string choice_of(int fighter) {
    std::lock_guard lk(g_mx);
    auto it = g_choice.find(fighter);
    return it == g_choice.end() ? std::string() : it->second;
}
void save_choices() {
    Json j;
    j.kind = Json::Object;
    {
        std::lock_guard lk(g_mx);
        for (auto& [f, k] : g_choice) {
            Json v;
            v.kind = Json::String;
            v.s = k;
            j.obj.emplace_back(std::to_string(f), v);
        }
    }
    costumes::set_voice_choices(j);
}

// ---- what is served: the choices the game hears now ----
bool read_option(int64_t& out) {
    if (!m_opt_get) return false;
    const Ret r = call(m_opt_get, nullptr, { arg_i32(kOptVoiceLanguage) });
    if (r.exception_thrown) return false;
    out = static_cast<int32_t>(r.dword);
    return true;
}
bool chara_lang(int fighter, int64_t& out) {
    if (!m_chara_lang) return false;
    const Ret r = call(m_chara_lang, nullptr, { arg_i32(fighter) });
    if (r.exception_thrown) return false;
    out = static_cast<int32_t>(r.dword);
    return true;
}
void apply(const char* why) {
    if (!loader() || !m_opt_get || !m_chara_lang) return;
    int64_t opt = -1;
    const bool opt_ok = read_option(opt);
    std::map<int, std::string> choice;
    std::vector<Slot> slots;
    { std::lock_guard lk(g_mx); choice = g_choice; slots = g_slots; }
    std::string keys, said;
    for (auto& [fighter, key] : choice) {
        const Slot* s = nullptr;
        for (auto& x : slots) if (x.key == key) { s = &x; break; }
        if (!s) continue;
        int64_t plays = -1;
        const bool lang_ok = chara_lang(fighter, plays);
        const bool heard = opt_ok && opt == kVoiceCustom && lang_ok && plays == s->lang;
        said += (said.empty() ? "" : "; ") + std::string("fighter ") + std::to_string(fighter) + " \"" + s->name + "\" " +
                (heard ? "served" : !lang_ok ? "not served (its language not read)" : opt != kVoiceCustom ? "asleep (Voice Language is not Custom)"
                                                                                                    : (std::string("asleep (the game plays it in ") + lang_word(plays) + ")").c_str());
        if (heard) keys += (keys.empty() ? "" : ",") + key;
    }
    static std::string g_said;               // the last reasons logged: a slot left asleep is told once, not silently
    if (keys == g_applied && said == g_said) return;
    g_said = said;
    const int r = f_apply(keys.c_str());
    g_applied = keys;
    logf("voice choices (%s): the game's Voice Language %lld%s; %s -> the loader serves %d file(s)", why, static_cast<long long>(opt),
         opt == kVoiceCustom ? " (Custom)" : "", said.empty() ? "none chosen" : said.c_str(), r);
}

// ---- the screen's parts ----
struct Grid {
    Obj* param = nullptr;
    Obj* scroll = nullptr;                   // app.UIPartsScrollGrid
    Obj* players = nullptr;                  // List<UInt32>: list index -> fighter
    Obj* values = nullptr;                   // List<app.Option.SubOptionValue>
};
bool grid_of(Obj* param, Grid& g) {
    g = Grid{};
    g.param = param;
    Obj* fss = get_obj(param, "FighterSelectSimple");
    g.scroll = fss ? get_obj(fss, "mScrollGrid") : nullptr;
    g.players = fss ? get_obj(fss, "mListPlayerType") : nullptr;
    g.values = get_obj(param, "ValueList");
    return alive(g.scroll) && alive(g.players) && alive(g.values);
}
int fighter_at(const Grid& g, int list_index) {
    if (list_index < 0 || list_index >= list_count(g.players)) return -1;
    const Ret r = call(g.players, "get_Item", { arg_i32(list_index) });
    return r.exception_thrown ? -1 : static_cast<int>(r.dword);
}
Obj* entry_of(const Grid& g, int fighter) {
    for (int i = 0, n = list_count(g.values); i < n; ++i) {
        Obj* e = list_item(g.values, i);
        int64_t k = -1;
        if (int_field(e, "Key", k) && k == fighter) return e;
    }
    return nullptr;
}
int cursor_fighter(const Grid& g) {
    if (!m_sel_index) return -1;
    const Ret r = call(m_sel_index, g.scroll);
    return r.exception_thrown ? -1 : fighter_at(g, static_cast<int32_t>(r.dword));
}
// What a fighter's card holds: the slot (index in its slots, 0-based) when its choice is one and the card holds that slot's
// language; -1 otherwise
int slot_shown(int fighter, int64_t value, const std::vector<Slot>& mine, std::string* key = nullptr) {
    const std::string k = choice_of(fighter);
    if (k.empty()) return -1;
    for (size_t i = 0; i < mine.size(); ++i)
        if (mine[i].key == k) {
            if (mine[i].lang != value) return -1;
            if (key) *key = k;
            return static_cast<int>(i);
        }
    return -1;
}

// ---- the cycle: ChangeLanguage ----
constexpr int kCall = REFRAMEWORK_HOOK_CALL_ORIGINAL;

int pre_change(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    tl_step = Step{};
    if (argc < 2 || g_closing.load(std::memory_order_relaxed)) return kCall;
    try {
        Grid g;
        if (!grid_of(reinterpret_cast<Obj*>(argv[1]), g)) return kCall;
        const int fighter = cursor_fighter(g);
        const std::vector<Slot> mine = slots_of(fighter);
        if (fighter < 0 || mine.empty()) return kCall;           // no voice mod for that fighter: the game's own EN <-> JP
        Obj* e = entry_of(g, fighter);
        int64_t v = -1;
        if (!e || !int_field(e, "Value", v) || (v != kJpn && v != kEng)) {
            logf("voice choices: fighter %d: its entry not read: the game's own turn", fighter);
            return kCall;
        }
        // where the card is, where it goes: EN -> JP -> C1 -> ... -> Cn -> EN
        const int at = slot_shown(fighter, v, mine);
        Step s;
        s.on = true;
        s.entry = e;
        s.fighter = fighter;
        s.before = v;
        s.from = at >= 0 ? "C" + std::to_string(at + 1) : lang_word(v);
        if (at < 0 && v == kEng) { s.wanted = kJpn; s.to = "JP"; }
        else if (at < 0 || at + 1 < static_cast<int>(mine.size())) {
            const Slot& n = mine[static_cast<size_t>(at + 1)];
            s.wanted = n.lang;
            s.key = n.key;
            s.to = "C" + std::to_string(at + 2);
        } else { s.wanted = kEng; s.to = "EN"; }
        // the game turns the entry to the other language: it starts from the other one of the value wanted
        const int64_t start = s.wanted == kJpn ? kEng : kJpn;
        if (start != v && !set_int_field(e, "Value", start)) { logf("voice choices: fighter %d: its entry not written: the game's own turn", fighter); return kCall; }
        tl_step = s;
    } catch (...) { tl_step = Step{}; logf("voice choices: EXCEPTION before the game's ChangeLanguage: its own turn"); }
    return kCall;
}
void post_change(void**, REFrameworkTypeDefinitionHandle, unsigned long long) {
    Step s = tl_step;
    tl_step = Step{};
    if (!s.on) return;
    try {
        int64_t now = -1;
        if (!int_field(s.entry, "Value", now) || now != s.wanted) {
            set_int_field(s.entry, "Value", s.before);
            logf("voice choices: fighter %d: the game's ChangeLanguage left its entry at %lld, not %lld (%s): put back to %s, no step", s.fighter,
                 static_cast<long long>(now), static_cast<long long>(s.wanted), s.to.c_str(), lang_word(s.before));
            return;
        }
        std::string name;
        {
            std::lock_guard lk(g_mx);
            if (s.key.empty()) g_choice.erase(s.fighter);
            else g_choice[s.fighter] = s.key;
            for (auto& x : g_slots) if (x.key == s.key) name = x.name;
        }
        logf("voice choices: fighter %d: %s -> %s%s", s.fighter, s.from.c_str(), s.to.c_str(), name.empty() ? "" : (" \"" + name + "\"").c_str());
        save_choices();
        apply("a choice changed");
    } catch (...) { logf("voice choices: EXCEPTION after the game's ChangeLanguage"); }
}

void start_check() {
    init();
    g_check.add(m_change, "app.UIFlowCharacterVoiceLanguage.Param.ChangeLanguage()");
    g_check.start(kCodecheckCache, "voice choices");
    g_check_started = true;
}
void install_hooks() {
    g_hooks_done = true;
    g_check.log_summary();
    if (g_check.failed()) { logf("voice choices: the code check failed: no voice mod in the cycle"); return; }
    const auto& e = g_check.entry(0);
    Method* m = g_check.method(0);
    if (!m) { logf("hook %s: not found (game update?)", e.label.c_str()); return; }
    if (!g_check.unique(0)) {
        logf("hook %s: REFUSED (R18): %d other method(s) enter its code, e.g. %s", e.label.c_str(), e.shared, g_check.other_label(0).c_str());
        return;
    }
    g_hooked = m->add_hook(pre_change, post_change, false) != 0;
    logf("hook %s: %s", e.label.c_str(), g_hooked ? "hooked" : "not hooked");
}

// The screen's param while it runs (for this frame only, R35)
Obj* running() {
    if (!t_param || !m_active) return nullptr;
    auto* fm = api().get_managed_singleton("app.UIFlowManager");
    Obj* hs = fm ? get_obj(reinterpret_cast<Obj*>(fm), "_Handles") : nullptr;
    for (int i = 0, n = list_count(hs); i < n; ++i) {
        Obj* h = list_item(hs, i);
        Obj* p = h ? get_obj(h, "<Param>k__BackingField") : nullptr;
        if (!p || p->get_type_definition() != t_param) continue;
        const Ret r = call(m_active, nullptr, { arg_obj(h) });
        if (!r.exception_thrown && (r.dword & 0xFF)) return p;
    }
    return nullptr;
}

// ---- the badge: the card's text that tells EN from JP ----
struct Node { std::string path; Obj* obj = nullptr; bool text = false, vis = false; std::string msg; };
void collect(Obj* ctrl, const std::string& path, bool vis, int depth, std::vector<Node>& out) {
    if (!ctrl || depth > 8 || out.size() > 400) return;
    for (Obj* c = call_obj(ctrl, "get_Child"); c && out.size() <= 400; c = call_obj(c, "get_Next")) {
        Node n;
        n.obj = c;
        n.path = path + "/" + str(call_obj(c, "get_Name"));
        const Ret rv = call(c, "get_Visible");
        n.vis = vis && !rv.exception_thrown && (rv.byte & 1);
        n.text = type_name(c) == "via.gui.Text";
        if (n.text) n.msg = str(call_obj(c, "get_Message"));
        out.push_back(n);
        collect(c, n.path, n.vis, depth + 1, out);
    }
}
Obj* node_at(Obj* card, const std::string& path) {
    Obj* at = card;
    for (size_t k = 1; at && k < path.size();) {
        size_t e = path.find('/', k);
        if (e == std::string::npos) e = path.size();
        const std::string name = path.substr(k, e - k);
        Obj* hit = nullptr;
        for (Obj* c = call_obj(at, "get_Child"); c; c = call_obj(c, "get_Next"))
            if (str(call_obj(c, "get_Name")) == name) { hit = c; break; }
        at = hit;
        k = e + 1;
    }
    return at;
}
struct Card { Obj* item = nullptr; int fighter = -1; int64_t value = -1; };
std::vector<Card> cards_of(const Grid& g) {
    std::vector<Card> out;
    if (!m_items || !m_list_index) return out;
    Obj* items = call_obj(m_items, g.scroll);
    if (!items) return out;
    const Ret rl = call(items, "get_Length");
    const int n = rl.exception_thrown ? 0 : static_cast<int32_t>(rl.dword);
    for (int i = 0; i < n && i < 64; ++i) {
        Obj* item = call_obj(items, "Get", { arg_i32(i) });
        if (!item) item = call_obj(items, "get_Item", { arg_i32(i) });
        if (!item) continue;
        const Ret ri = call(m_list_index, item);
        const int fighter = ri.exception_thrown ? -1 : fighter_at(g, static_cast<int32_t>(ri.dword));
        if (fighter < 0) continue;
        Card c{ item, fighter, -1 };
        int_field(entry_of(g, fighter), "Value", c.value);
        out.push_back(c);
    }
    return out;
}
// Once per visit (and again a few times while the cards are not ready): the path of the text that differs between the JP cards
// and the EN cards, for each language. Read before anything is written on them.
void find_badge(const std::vector<Card>& cards) {
    std::vector<std::vector<Node>> jp, en;
    for (auto& c : cards) {
        if (c.value != kJpn && c.value != kEng) continue;
        auto& to = c.value == kJpn ? jp : en;
        if (to.size() >= 4) continue;                // enough to compare
        std::vector<Node> nodes;
        collect(c.item, "", true, 0, nodes);
        to.push_back(std::move(nodes));
    }
    if (!g_tree_logged && !jp.empty() && !en.empty()) {        // the cards' parts, once a session (what the test reads)
        g_tree_logged = true;
        for (auto* set : { &jp, &en })
            for (auto& n : set->front())
                logf("voice choices: a %s card: %s%s%s%s", set == &jp ? "JP" : "EN", n.path.c_str(), n.vis ? "" : " (hidden)", n.text ? " text: " : "",
                     n.text ? n.msg.c_str() : "");
    }
    if (jp.empty() || en.empty()) return;                   // one language on every card: nothing to compare yet
    auto shown = [](const std::vector<Node>& nodes, const std::string& p, std::string& msg) {
        for (auto& n : nodes) if (n.path == p) { msg = n.msg; return n.text && n.vis && !n.msg.empty(); }
        return false;
    };
    // a text shown with the same words on every card of one language, and on the other language's cards either not shown or
    // shown with one same other word (the badge's other language): never a fighter's name (one per card)
    auto find = [&](const std::vector<std::vector<Node>>& mine, const std::vector<std::vector<Node>>& other, Badge& out) {
        for (auto& n : mine.front()) {
            if (!n.text || !n.vis || n.msg.empty() || n.msg.size() > 12) continue;
            bool same = true, differs = true;
            std::string theirs;
            for (auto& card : mine) { std::string m; same = same && shown(card, n.path, m) && m == n.msg; }
            for (auto& card : other) {
                std::string m;
                if (!shown(card, n.path, m)) continue;
                differs = differs && m != n.msg && (theirs.empty() || m == theirs);
                theirs = m;
            }
            if (same && differs) { out.path = n.path; out.found = true; return; }
        }
    };
    find(jp, en, g_badge[0]);
    find(en, jp, g_badge[1]);
    g_badge_looked = true;
    if (!g_badge[0].found && !g_badge[1].found && g_badge_tries < 8) return;   // said at the last try
    logf("voice choices: the cards' badge: JP %s, EN %s", g_badge[0].found ? g_badge[0].path.c_str() : "not found",
         g_badge[1].found ? g_badge[1].path.c_str() : "not found");
    if (!g_badge[0].found && !g_badge[1].found) logf("voice choices: no text of the cards tells EN from JP (a picture badge?): C1, C2 show on the guide bar only");
}

void screen_frame(Obj* param) {
    Grid g;
    if (!grid_of(param, g)) return;
    // the entries the game changed without ChangeLanguage (what the hook did not see): logged
    {
        std::vector<uint32_t> keys;
        std::vector<int64_t> vals;
        for (int i = 0, n = list_count(g.values); i < n && i < 64; ++i) {
            Obj* e = list_item(g.values, i);
            int64_t k = -1, v = -1;
            int_field(e, "Key", k);
            int_field(e, "Value", v);
            keys.push_back(static_cast<uint32_t>(k));
            vals.push_back(v);
        }
        if (!g_seen_keys.empty() && keys == g_seen_keys && vals != g_seen_values && !g_hooked)
            for (size_t i = 0; i < vals.size(); ++i)
                if (vals[i] != g_seen_values[i]) logf("voice choices: fighter %u turned to %s by the game (no hook: no voice mod in the cycle)", keys[i], lang_word(vals[i]));
        g_seen_keys = std::move(keys);
        g_seen_values = std::move(vals);
    }
    const std::vector<Card> cards = cards_of(g);
    // the badge looked for once both languages are on the cards (a few tries: the cards' texts may not be written yet)
    if (!g_badge_looked && g_badge_tries < 8 && (g_frame % 15) == 0 &&
        std::any_of(cards.begin(), cards.end(), [](const Card& c) { return c.value == kJpn; }) &&
        std::any_of(cards.begin(), cards.end(), [](const Card& c) { return c.value == kEng; })) {
        ++g_badge_tries;
        find_badge(cards);
        if (!g_badge[0].found && !g_badge[1].found && g_badge_tries < 8) g_badge_looked = false;   // again later
    }
    // the badges: "C<n>" on the cards that hold a slot, the game's words back on the others
    std::map<Obj*, std::string> want;
    for (auto& c : cards) {
        const std::vector<Slot> mine = slots_of(c.fighter);
        if (mine.empty()) continue;
        const int at = slot_shown(c.fighter, c.value, mine);
        if (at < 0) continue;
        const Badge& b = g_badge[c.value == kJpn ? 0 : 1];
        if (!b.found) continue;
        if (Obj* t = node_at(c.item, b.path)) want[t] = "C" + std::to_string(at + 1);
    }
    for (auto it = g_written.begin(); it != g_written.end();) {
        if (want.count(it->first)) { ++it; continue; }
        // no slot on that card any more: the game's words back, unless the game wrote its own since
        if (alive(it->first) && str(call_obj(it->first, "get_Message")) == it->second.ours) ui::set_text(it->first, it->second.original.c_str());
        it = g_written.erase(it);
    }
    for (auto& [t, words] : want) {
        auto it = g_written.find(t);
        const std::string now = str(call_obj(t, "get_Message"));
        if (it == g_written.end()) g_written[t] = { now, words };
        else if (now != words && now != it->second.ours) it->second.original = now;   // the game wrote its own since: that is the one to put back
        it = g_written.find(t);
        it->second.ours = words;
        if (now != words) ui::set_text(t, words.c_str());
    }
    // the name of the cursor's slot on the guide bar
    const SF6CoreAPI* a = ui::core();
    const int fighter = cursor_fighter(g);
    if (fighter >= 0 && a && ui::client() && SF6CORE_HAS(a, guide_entry)) {
        const std::vector<Slot> mine = slots_of(fighter);
        int64_t v = -1;
        int_field(entry_of(g, fighter), "Value", v);
        const int at = mine.empty() ? -1 : slot_shown(fighter, v, mine);
        if (at >= 0) {
            const std::string word = "C" + std::to_string(at + 1) + ": " + mine[static_cast<size_t>(at)].name;
            if (SF6CORE_HAS(a, guide_entry_at)) a->guide_entry_at(ui::client(), kGuideId, -1, word.c_str(), 1);   // right end (Wael 15/12)
            else a->guide_entry(ui::client(), kGuideId, -1, word.c_str());                                        // an older core
        }
    }
}

void screen_left() {
    g_up = false;
    g_written.clear();                         // the screen's texts went with it
    g_seen_keys.clear();
    g_seen_values.clear();
    g_badge_looked = false;
    g_badge_tries = 0;
    g_badge[0] = g_badge[1] = Badge{};
    logf("voice choices: Character-Specific Settings closed");
    apply("the screen closed");
}

bool g_started = false;

}  // namespace

void frame() {
    if (g_closing.load(std::memory_order_relaxed)) return;
    try {
        if (!g_listed) {
            init();
            if (!read_slots()) return;
        }
        {
            std::lock_guard lk(g_mx);
            if (g_slots.empty()) return;               // no voice mod: nothing more, ever
        }
        if (!g_hooks_done) {
            if (!g_check_started) start_check();
            if (g_check.done()) install_hooks();
        }
        if (!g_started) { g_started = true; apply("start"); }
        if (!g_up && ++g_look < kLookEvery) return;
        g_look = 0;
        if (Obj* p = running()) {
            if (!g_up) { g_up = true; logf("voice choices: Character-Specific Settings open"); }
            g_gone = 0;
            screen_frame(p);
        } else if (g_up && ++g_gone >= kGoneFrames) {
            screen_left();
        }
    } catch (...) { logf("voice choices: EXCEPTION in its frame"); }
}

void tick(uint32_t events) {
    if (!(events & EV_TITLE_END) || !g_started) return;
    try { apply("the title left"); } catch (...) {}
}

}  // namespace slots::voicechoice
