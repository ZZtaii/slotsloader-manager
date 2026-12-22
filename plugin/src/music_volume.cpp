// SF6 Slots -- music volume per track (Wael 06/12: "sur l'écran du Lecteur de musique, avec Y on change le volume PAR musique; un
// fichier global avec chaque musique et son volume").
//
// What the game does (PC1's static read of the 10/12 dump, build 2.0500.001; everything found here by name, the offsets only
// cross-checked in the log):
//   - Every music start goes through app.sound.SoundBGMManager.playBGM(Int32 instance, UInt32, Boolean) (its other overload and
//     every flow call it); stop: stopBGM(Int32, UInt32, UInt32). The track of an instance: getKeyAll(Int32) = the catalogue's
//     BgmUiDataUserDataRecord.ManageId (7 SSSS NNN).
//   - The music's level is the global game parameter GLOBAL_RTPC_TYPE.VOL_BGM, set by the static
//     app.sound.SoundManager.setGlobalRtpc(type, Single); the player's own value is SoundManager.VolumeBgmGameParameter, written by
//     the option's event (app.Option.UpdatedOptionValueEvent: the live slider, SavedOptionValueEvent: boot / save), which also
//     sets VOL_BGM back to it. That field is read, never written; the option is never written.
//   - The Music Player (GUI ui51100: the gallery, the Device menu, Training) waits for its keys in the flow state
//     app.UIFlowMusicPlayer.Wait (OnUpdate), with the Digital ids its setupButtons binds for the tab shown.
//
// What this does:
//   - playBGM's hook keeps the instance (any thread: numbers only); the next LateUpdateBehavior reads its track and sets VOL_BGM
//     to the track's percent of the player's own value (music_volume_logic.hpp value_for); a track at 100 % after one that was
//     not, or the current track stopped: the player's own value back. An option event: the same again (the event put the
//     player's value back). A global parameter moves every music at once (a crossfade's old track too): accepted.
//   - In the Music Player, while its Wait state runs: pad Y (or the key the game gives Y in its menus, T by default: read from
//     the game's key assignment, the same place on AZERTY) on the focused track starts the volume mode, only on the "All" tab
//     (Wael 06/12: on "Tout" pad Y does nothing; a playlist tab binds the game's Edit Playlist to that button and keeps it). The panel's series line shows "Music Volume - 80 % +" (the game's own word, our line in
//     locale.json), Left / Right change it by 5 (heard at once when the track is the one playing), Y or Back leave. Meanwhile
//     the screen's agent has its input blocked and the Wait state's OnUpdate is skipped (when it returns nothing): the game acts
//     on none of those presses. Both given back once every key of ours is up.
//   - Options > Audio, Basic Sound Settings: the row "Training Music Volume" (Wael 19/12), 0..10, default 10, right under the
//     game's Battle Hub row: in offline Training every music (the Music Player's playlist too: one global parameter) plays at
//     value / 10 of its level, its track's percent included; 0 = no music there; nothing changes anywhere else. Training: the
//     Training Lab's test (training_now), read every frame: entering or leaving it sets VOL_BGM again at once. The row is the
//     Native Core's placed slider (row_frame); its value is the file's "training".
//   - The file: reframework/data/SF6_CostumeSlots_data/music_volumes.json (music_volume_logic.hpp), every track the Music
//     Player lists with its title, read again when its time changes (at the next music start, the Music Player's next visit),
//     written through a temporary file. Missing or unreadable: every track at 100, one log line, and an unreadable one is never
//     written over.
//
// The focused track's number: the Music Player's own list (the param's DisplayBgmList, app.UIFlowMusicPlayer.BgmInfo { Index,
// BgmNo }: BgmNo is the key of the param's catalogue BGMList and the record's ManageId, read in game 06/12; the element at the
// ScrollList's SelectedIndex, its record's title checked against the panel's), else a track the game played from that row (the panel's
// title then, a confirm pressed just before). Each step is logged; a test build logs every music start, stop and option event,
// and every change of the playing track SoundPlayerManager says without a playBGM (the menus' Wwise states: open question).
//
// Hooks: only after the R18 code check (codecheck_rt.hpp, cache codecheck_musicvol.txt). Never a hook on a getter (folded).
#include "slots.hpp"
#include "slots_ui.hpp"
#include "codecheck_rt.hpp"
#include "music_volume.hpp"
#include "music_volume_logic.hpp"
#include "name_scroll.hpp"
#include "words.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#pragma comment(lib, "user32.lib")   // GetForegroundWindow / GetAsyncKeyState / MapVirtualKeyW

namespace slots::musicvol {
namespace {

constexpr const char* kFile = "reframework/data/SF6_CostumeSlots_data/music_volumes.json";
constexpr const char* kCodecheckCache = "reframework/data/SF6_CostumeSlots_data/codecheck_musicvol.txt";
constexpr bool kLogDefault = true;           // test build: every music start in the log until the file says "log": false
constexpr const char* kGui = "ui51100";      // the Music Player's GUI (music_titles.cpp)
constexpr const char* kItem = "p_BGMListItem_";
constexpr const char* kDetail = "c_detail";
constexpr const char* kTitle = "e_text_name";
constexpr uint32_t kWaitGone = 2;            // frames without the Wait state's OnUpdate: the Music Player is not waiting for keys
constexpr uint32_t kDecideWindow = 20;       // a track the game starts this soon after a confirm on the Music Player: the focused row's
constexpr uint32_t kDiagEvery = 30;          // test build only: SoundPlayerManager's playing track looked at, for the log
constexpr int kModeGamepad = 1, kModeKeyboard = 2;   // app.InputGuideMode
constexpr int kIdYMenus = 295;               // app.InputAssign.Digital.Id UIOpenCharaBgmSelectSetting: the menus' Y (T on a keyboard)
constexpr int kIdChildTabL = 75, kIdChildTabR = 76;   // app.InputAssign.Digital.Id UIChildTabL / R: the menus' L2 / R2 (pad BtnL2 / BtnR2, keyboard W / C on AZERTY)
constexpr int kIdDecide = 63, kIdCancel = 64, kIdUp = 65, kIdDown = 66, kIdLeft = 67, kIdRight = 68;

// ---- hooks --------------------------------------------------------------------------------------------------------------
enum Hook : size_t { kPlay, kStop, kOptUpdated, kOptSaved, kWait, kPlay2, kTrigger, kHooks };
codecheck::Batch g_check;
bool g_check_started = false, g_hooks_done = false, g_ready = false;
bool g_play_static = false, g_play2_static = false, g_stop_static = false, g_trigger_static = false;
std::atomic<bool> g_skip_ok{ false };        // Wait.OnUpdate returns nothing: it may be skipped

enum EvType : uint8_t { EvPlay, EvPlay2, EvStop, EvOptUpdated, EvOptSaved, EvTrigger };
struct Ev {
    EvType type = EvPlay;
    int32_t inst = 0;
    uint32_t a = 0, b = 0;
    int ret = -1;                             // playBGM's answer: 1 true, 0 false, -1 not known
    uintptr_t mgr = 0;                        // the SoundBGMManager (compared, used only when alive)
    DWORD tid = 0;
    uint32_t frame = 0;
};
std::mutex g_qmx;
std::vector<Ev> g_q;
std::atomic<uint32_t> g_qn{ 0 }, g_qdropped{ 0 };
void push(const Ev& e) {
    std::lock_guard lk(g_qmx);
    if (g_q.size() >= 256) { g_qdropped.fetch_add(1); return; }
    g_q.push_back(e);
    g_qn.store(static_cast<uint32_t>(g_q.size()));
}
constexpr int kCall = REFRAMEWORK_HOOK_CALL_ORIGINAL, kSkipOriginal = REFRAMEWORK_HOOK_SKIP_ORIGINAL;

// playBGM: the call kept from pre to post (nested calls: a small stack per thread)
struct PlayCall { Ev e; bool on = false; };
thread_local PlayCall tl_play[4];
thread_local int tl_depth = 0;

int pre_play(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    const int d = tl_depth++;
    if (d < 0 || d >= 4) return kCall;
    PlayCall& c = tl_play[d];
    c.on = false;
    const int at = g_play_static ? 1 : 2;      // argv[0] the thread's context, [1] this for an instance method
    if (argc < at + 3 || g_closing.load(std::memory_order_relaxed)) return kCall;
    c.e = Ev{};
    c.e.type = EvPlay;
    c.e.inst = static_cast<int32_t>(reinterpret_cast<uintptr_t>(argv[at]));
    c.e.a = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(argv[at + 1]));
    c.e.b = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(argv[at + 2]) & 0xFF);
    c.e.mgr = g_play_static ? 0 : reinterpret_cast<uintptr_t>(argv[1]);
    c.e.tid = GetCurrentThreadId();
    c.e.frame = g_frame;
    c.on = true;
    return kCall;
}
void post_play(void** ret_val, REFrameworkTypeDefinitionHandle, unsigned long long) {
    const int d = --tl_depth;
    if (d < 0) { tl_depth = 0; return; }
    if (d >= 4 || !tl_play[d].on) return;
    tl_play[d].on = false;
    Ev e = tl_play[d].e;
    e.ret = ret_val ? static_cast<int>(reinterpret_cast<uintptr_t>(*ret_val) & 0xFF) : -1;
    push(e);
}
// The other overload (Int32, Boolean): logged only, to see whether it goes through the hooked one
int pre_play2(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    const int at = g_play2_static ? 1 : 2;
    if (argc < at + 2 || g_closing.load(std::memory_order_relaxed)) return kCall;
    Ev e;
    e.type = EvPlay2;
    e.inst = static_cast<int32_t>(reinterpret_cast<uintptr_t>(argv[at]));
    e.b = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(argv[at + 1]) & 0xFF);
    e.tid = GetCurrentThreadId();
    e.frame = g_frame;
    push(e);
    return kCall;
}
int pre_stop(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    const int at = g_stop_static ? 1 : 2;
    if (argc < at + 3 || g_closing.load(std::memory_order_relaxed)) return kCall;
    Ev e;
    e.type = EvStop;
    e.inst = static_cast<int32_t>(reinterpret_cast<uintptr_t>(argv[at]));
    e.a = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(argv[at + 1]));
    e.b = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(argv[at + 2]));
    e.tid = GetCurrentThreadId();
    e.frame = g_frame;
    push(e);
    return kCall;
}
int pre_trigger(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    const int at = g_trigger_static ? 1 : 2;
    if (argc < at + 1 || g_closing.load(std::memory_order_relaxed)) return kCall;
    Ev e;
    e.type = EvTrigger;
    e.inst = static_cast<int32_t>(reinterpret_cast<uintptr_t>(argv[at]));
    e.tid = GetCurrentThreadId();
    e.frame = g_frame;
    push(e);
    return kCall;
}
void post_opt_updated(void**, REFrameworkTypeDefinitionHandle, unsigned long long) {
    Ev e;
    e.type = EvOptUpdated;
    e.tid = GetCurrentThreadId();
    e.frame = g_frame;
    push(e);
}
void post_opt_saved(void**, REFrameworkTypeDefinitionHandle, unsigned long long) {
    Ev e;
    e.type = EvOptSaved;
    e.tid = GetCurrentThreadId();
    e.frame = g_frame;
    push(e);
}

// The Music Player's Wait state: seen (its object, the frame), and skipped while the volume mode has the keys
std::atomic<uintptr_t> g_wait_obj{ 0 };
std::atomic<uint32_t> g_wait_seen{ 0 };
std::atomic<bool> g_wait_any{ false };
std::atomic<bool> g_skip{ false };
std::atomic<uint32_t> g_skipped{ 0 };
int pre_wait(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (argc >= 2) g_wait_obj.store(reinterpret_cast<uintptr_t>(argv[1]));
    g_wait_seen.store(g_frame);
    g_wait_any.store(true);
    if (g_skip.load() && g_skip_ok.load()) { g_skipped.fetch_add(1); return kSkipOriginal; }
    return kCall;
}

// ---- the game's sound ------------------------------------------------------------------------------------------------
TD* t_bgm = nullptr;                         // app.sound.SoundBGMManager
TD* t_sound = nullptr;                       // app.sound.SoundManager
Method* m_key = nullptr;                     // SoundBGMManager.getKeyAll(Int32)
Method* m_set = nullptr;                     // SoundManager.setGlobalRtpc(GLOBAL_RTPC_TYPE, Single)
bool g_set_static = true;
API::Field* f_base = nullptr;                // SoundManager.VolumeBgmGameParameter
bool g_base_float = true;
int32_t g_vol_bgm = 0;                       // GLOBAL_RTPC_TYPE.VOL_BGM
Method* m_opt_get = nullptr;                 // app.Option.GetOptionValue (static), for the log
TD* t_spm = nullptr;                         // SoundPlayerManager, for the log
API::Field* f_playing = nullptr;
API::Field* f_device = nullptr;
API::Field* f_battle = nullptr;
bool g_positive_seen = false;                // a player's value above 0 was seen: the 0..100 reading (music_volume_logic.hpp)

struct Current { bool valid = false; int32_t inst = 0; uint32_t key = 0; };
Current g_cur;
bool g_ours = false;                         // VOL_BGM holds a value of ours (not the player's own)
float g_ours_value = 0;
uint32_t g_last_event_frame = 0;             // a playBGM / stopBGM seen (the test build's look at SoundPlayerManager)
bool g_training = false;                     // the player is in offline Training (training_now): the file's "training" applies

// ---- the file ---------------------------------------------------------------------------------------------------------
File g_file;
bool g_file_loaded = false, g_file_broken = false;
FILETIME g_file_time{};
bool g_file_have_time = false;
bool g_log = kLogDefault;

bool file_time(FILETIME& out) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExA(kFile, GetFileExInfoStandard, &d)) return false;
    out = d.ftLastWriteTime;
    return true;
}
void load_file(const char* why) {
    FILETIME t{};
    const bool have = file_time(t);
    g_file_loaded = true;
    g_file_have_time = have;
    g_file_time = t;
    g_file_broken = false;
    const std::string text = have ? read_file(kFile) : std::string();
    if (!have || text.empty()) {
        g_file = File{};
        g_log = kLogDefault;
        logf("music volume: %s not there (%s): every track at 100 %%; it is written at the first change or the Music Player's visit", kFile, why);
        return;
    }
    File f;
    std::string err;
    int skipped = 0;
    if (!parse(text, f, err, skipped)) {
        g_file = File{};
        g_file_broken = true;
        g_log = kLogDefault;
        logf("music volume: %s unreadable (%s, %s): every track at 100 %%, and the file is not written over (fix or delete it)", kFile, err.c_str(), why);
        return;
    }
    g_file = std::move(f);
    g_log = g_file.log_set ? g_file.log : kLogDefault;
    size_t changed = 0;
    for (const auto& [id, tr] : g_file.tracks) changed += tr.volume != kDefault;
    logf("music volume: %s read (%s): %zu track(s), %zu not at 100 %%%s; log %s", kFile, why, g_file.tracks.size(), changed,
         skipped ? (", " + std::to_string(skipped) + " entr(ies) left out").c_str() : "", g_log ? "on" : "off");
}
// Read again when its time changed (a hand edit)
void reload_if_changed(const char* why) {
    FILETIME t{};
    const bool have = file_time(t);
    if (!g_file_loaded || have != g_file_have_time || (have && CompareFileTime(&t, &g_file_time) != 0)) load_file(why);
}
bool save_file(const char* why) {
    if (g_file_broken) { logf("music volume: not written (%s): %s is unreadable, kept as it is", why, kFile); return false; }
    g_file.log = g_log;
    g_file.log_set = true;
    const bool ok = write_file(kFile, write(g_file));
    if (ok) { g_file_have_time = file_time(g_file_time); g_file_loaded = true; }
    logf("music volume: %s %s (%s, %zu track(s))", kFile, ok ? "written" : "NOT written (the write failed)", why, g_file.tracks.size());
    return ok;
}

// ---- small readers ----------------------------------------------------------------------------------------------------
std::string tname(TD* t) { return t ? t->get_full_name() : std::string("?"); }
// A type's instance fields, its own and its parents'
template <class F> void each_field(TD* td, F&& fn) {
    int guard = 0;
    for (TD* t = td; t && guard < 12; t = t->get_parent_type(), ++guard)
        for (API::Field* f : t->get_fields())
            if (f && !f->is_static()) fn(f);
}
Obj* ref_of(Obj* o, API::Field* f) {
    TD* ft = f ? f->get_type() : nullptr;
    if (!o || !ft || ft->is_valuetype()) return nullptr;
    void* p = f->get_data_raw(o, false);
    Obj* v = p ? *reinterpret_cast<Obj**>(p) : nullptr;
    return alive(v) ? v : nullptr;
}
bool contains_ci(const char* s, const char* part) {
    if (!s) return false;
    std::string a(s), b(part);
    for (auto& c : a) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    for (auto& c : b) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return a.find(b) != std::string::npos;
}
bool shown(Obj* c) {
    bool ok = false;
    const bool v = c && call_bool(c, "get_ActualVisible", {}, &ok);
    return ok && v;
}
std::string msg_of(Obj* text) { return text ? str(call_obj(text, "get_Message")) : std::string(); }

// A list or an array: its count and its i-th object (struct elements: nullptr)
int count_of(Obj* list) {
    if (!list) return 0;
    TD* td = list->get_type_definition();
    static std::map<TD*, Method*> cache;
    auto it = cache.find(td);
    if (it == cache.end()) {
        Method* m = method_of(td, "get_Count", 0);
        if (!m) m = method_of(td, "get_Length", 0);
        it = cache.emplace(td, m).first;
    }
    if (!it->second) return 0;
    const Ret r = call(it->second, list);
    return r.exception_thrown ? 0 : static_cast<int>(r.dword);
}
Obj* item_of(Obj* list, int i) {
    TD* td = list ? list->get_type_definition() : nullptr;
    if (!td) return nullptr;
    static std::map<TD*, Method*> cache;
    auto it = cache.find(td);
    if (it == cache.end()) {
        Method* m = method_of(td, "get_Item", 1);
        if (!m) m = method_of(td, "Get", 1);
        if (!m) m = method_of(td, "GetValue", 1);
        TD* rt = m ? m->get_return_type() : nullptr;
        it = cache.emplace(td, (rt && rt->is_valuetype()) ? nullptr : m).first;
    }
    Obj* o = it->second ? call_obj(it->second, list, { arg_i32(i) }) : nullptr;
    return alive(o) ? o : nullptr;
}
bool is_list(Obj* o) {
    if (!o) return false;
    const std::string n = type_name(o);
    return n.rfind("System.Collections.Generic.List`1<", 0) == 0 || (n.size() > 2 && n.compare(n.size() - 2, 2, "[]") == 0);
}
// A record's track number: its ManageId, else the ManageId of an object it holds (one level)
uint32_t manage_id(Obj* o, std::string* via = nullptr) {
    if (!o) return 0;
    uint32_t id = 0;
    if (get_u32(o, "ManageId", id) && id) { if (via) via->clear(); return id; }
    int seen = 0;
    uint32_t found = 0;
    each_field(o->get_type_definition(), [&](API::Field* f) {
        if (found || ++seen > 32) return;
        Obj* v = ref_of(o, f);
        uint32_t x = 0;
        if (v && !is_list(v) && get_u32(v, "ManageId", x) && x) { found = x; if (via) *via = f->get_name(); }
    });
    return found;
}
Obj* record_of(Obj* o) {   // the object holding the ManageId (the element itself, or the one it holds)
    if (!o) return nullptr;
    uint32_t id = 0;
    if (get_u32(o, "ManageId", id) && id) return o;
    Obj* found = nullptr;
    int seen = 0;
    each_field(o->get_type_definition(), [&](API::Field* f) {
        if (found || ++seen > 32) return;
        Obj* v = ref_of(o, f);
        uint32_t x = 0;
        if (v && !is_list(v) && get_u32(v, "ManageId", x) && x) found = v;
    });
    return found;
}
// A record's title, in the game's language: its title message object's GUID (the catalogue's record holds three message objects,
// one GUID each: stages/loader/music_rsz.hpp; the title's field is the one named *Title*, else the first object field)
std::map<uint32_t, std::string> g_titles;    // by track, for this language
uint32_t g_titles_lang = 0xFFFFFFFFu;
std::string record_title(Obj* rec) {
    uint32_t id = 0;
    if (!rec || !get_u32(rec, "ManageId", id)) return {};
    if (g_titles_lang != words::version()) { g_titles.clear(); g_titles_lang = words::version(); }
    if (auto it = g_titles.find(id); it != g_titles.end()) return it->second;
    static std::map<TD*, API::Field*> title_f;
    TD* td = rec->get_type_definition();
    auto it = title_f.find(td);
    if (it == title_f.end()) {
        API::Field* named = nullptr;
        API::Field* first = nullptr;
        each_field(td, [&](API::Field* f) {
            TD* ft = f->get_type();
            if (!ft || ft->is_valuetype()) return;
            if (!first) first = f;
            if (!named && contains_ci(f->get_name(), "title")) named = f;
        });
        API::Field* use = named ? named : first;
        logf("music volume: a track's title from %s.%s (%s)", tname(td).c_str(), use ? use->get_name() : "?",
             named ? "its title field" : use ? "no field named Title: its first object field" : "no object field: no title");
        it = title_f.emplace(td, use).first;
    }
    Obj* msg = ref_of(rec, it->second);
    std::string title;
    if (msg) {
        static std::map<TD*, API::Field*> guid_f;
        TD* mt = msg->get_type_definition();
        auto g = guid_f.find(mt);
        if (g == guid_f.end()) {
            API::Field* gf = nullptr;
            each_field(mt, [&](API::Field* f) { if (!gf && f->get_type() && tname(f->get_type()) == "System.Guid") gf = f; });
            if (!gf) logf("music volume: %s has no System.Guid field: no title", tname(mt).c_str());
            g = guid_f.emplace(mt, gf).first;
        }
        if (g->second)
            if (void* p = g->second->get_data_raw(msg, false)) {
                uint8_t guid[16];
                std::memcpy(guid, p, 16);
                title = game_message(guid);
            }
    }
    g_titles[id] = title;
    return title;
}

// ---- the game's sound: read and set --------------------------------------------------------------------------------------
Obj* sound_manager() {
    Obj* sm = api().get_managed_singleton("app.sound.SoundManager");
    return alive(sm) ? sm : nullptr;
}
bool read_base(float& out) {
    Obj* sm = sound_manager();
    void* p = (sm && f_base) ? f_base->get_data_raw(sm, false) : nullptr;
    if (!p) return false;
    if (g_base_float) std::memcpy(&out, p, sizeof out);
    else { int32_t v = 0; std::memcpy(&v, p, sizeof v); out = static_cast<float>(v); }
    if (out > 0.5f && !g_positive_seen) {
        g_positive_seen = true;
        logf("music volume: the player's music value is %.1f (above 0): read as 0 (silent) to 100 (the top) from now on", out);
    }
    return true;
}
int option_value() {
    if (!m_opt_get) return -999;
    const Ret r = call(m_opt_get, nullptr, { arg_i32(551) });   // app.Option.ValueType SoundBGMVolume
    return r.exception_thrown ? -999 : static_cast<int32_t>(r.dword);
}
bool set_rtpc(float v) {
    if (!m_set) return false;
    double d = v;
    void* a = nullptr;
    std::memcpy(&a, &d, sizeof a);           // a Single argument goes as a double (core/src/display.cpp single_arg)
    Obj* self = g_set_static ? nullptr : sound_manager();
    if (!g_set_static && !self) return false;
    const Ret r = call(m_set, self, { arg_i32(g_vol_bgm), a });
    return !r.exception_thrown;
}
// The current track's percent on VOL_BGM. Returns what was done, for the log.
std::string apply(bool force_base) {
    float base = 0;
    if (!read_base(base)) return "SKIPPED: the player's music value could not be read (SoundManager / VolumeBgmGameParameter)";
    const int pct = g_cur.valid && g_cur.key ? volume_of(g_file, g_cur.key) : kDefault;
    const int tv = g_training ? clamp_training(g_file.training) : kTrainingDefault;   // offline Training: the row's value
    char b[200];
    if (pct == kDefault && tv == kTrainingDefault) {
        if (!g_ours && !force_base) { snprintf(b, sizeof b, "100 %%: left at the player's own %.1f", base); return b; }
        const bool ok = set_rtpc(base);
        g_ours = false;
        snprintf(b, sizeof b, "100 %%: the player's own %.1f set back%s", base, ok ? "" : " (setGlobalRtpc FAILED)");
        return b;
    }
    const float v = value_at(base, share_of(pct, tv), domain_for(g_positive_seen));
    const bool ok = set_rtpc(v);
    g_ours = ok;
    g_ours_value = v;
    if (tv == kTrainingDefault) snprintf(b, sizeof b, "%d %% of the player's %.1f: %.1f set%s", pct, base, v, ok ? "" : " (setGlobalRtpc FAILED)");
    else snprintf(b, sizeof b, "%d %% x Training %d / 10 of the player's %.1f: %.1f set%s", pct, tv, base, v, ok ? "" : " (setGlobalRtpc FAILED)");
    return b;
}

// ---- the Music Player ---------------------------------------------------------------------------------------------------
const SF6CoreAPI* A() { return ui::core(); }
SF6CoreClient* C() { return ui::client(); }

// ---- offline Training: Options > Audio's Training Music Volume (Wael 19/12) ------------------------------------------------------
// In Training: the Training Lab's test (1.5.3, proven in game; Profile Mod's zb_training_up is the same): the core's flow 3 (9,
// the Hub's training room, and 14, combo trials, left out), app.training.TrainingManager with its _tData, and the battle that runs
// not an online one (gBattle.Setting.IsOnline). Anything unreadable: not Training (the music as everywhere else).
constexpr int32_t kTrainingFlow = 3;
int battle_online() {                        // 1 online, 0 not, -1 unknown
    static API::Field* f = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        if (TD* gb = api().tdb()->find_type("gBattle")) f = gb->find_field("Setting");
        if (!f) logf("music volume: gBattle.Setting not found (game update?): Training is never seen, its row changes nothing");
    }
    void* raw = f ? f->get_data_raw(nullptr, false) : nullptr;
    Obj* s = raw ? *static_cast<Obj**>(raw) : nullptr;
    bool on = true;
    return alive(s) && get_bool(s, "IsOnline", on) ? (on ? 1 : 0) : -1;
}
bool training_now() {
    const SF6CoreAPI* a = A();
    if (!a || !a->get_flow_id || a->get_flow_id() != kTrainingFlow) return false;   // the flow first: nothing more read outside it
    Obj* tm = api().get_managed_singleton("app.training.TrainingManager");
    return alive(tm) && get_obj(tm, "_tData") && battle_online() == 0;
}
// Every frame: entering or leaving Training sets VOL_BGM again at once (a music already playing follows)
void training_frame() {
    const bool now = training_now();
    if (now == g_training) return;
    g_training = now;
    const std::string done = apply(false);
    logf("music volume: %s offline Training (Training Music Volume %d): %s", now ? "in" : "out of", clamp_training(g_file.training), done.c_str());
}

// The row: the Native Core's option service (core >= 0.9.8: opt_group_place, opt_set_value), one slider entry 0..10 placed in
// Options > Audio's Basic Sound Settings. The game draws it with its own slider row (InputType Slider, its value set 0..10 as its
// neighbours'), at the end of the section: right under its last row, Battle Hub Livestream Volume (556; Profile Mod's Breathing
// Music Volume sat there on 02/12), above the screen's own Restore Default Settings. The game never loads, resets or saves a placed
// row: its value is music_volumes.json's "training" (its Restore Default Settings leaves it as it is). Texts: the game's own
// "Music Volume" in our template with the game's word for Training (locale.json music.training_row), made again when they change
// (the game's language, the game's word found); a hand edit of the file's value reaches the row (opt_set_value).
constexpr int32_t kTabAudio = 4;             // app.Option.TabType.Audio (profile_mod/zen_options.inl)
constexpr int32_t kSectionBasicSound = 500;  // app.Option.GroupType of Basic Sound Settings (Master Volume ... Battle Hub)
constexpr int32_t kTidBattleHub = 556;       // app.Option.ValueType of the game's Battle Hub row (SoundManager.VolumeBhScreenStream)
constexpr int32_t kTidOursFrom = 100000;     // the core's TypeIds (100000 + n): not the game's rows
constexpr uint32_t kRowEvery = 30;           // the row's texts and value looked at this often (frames)
constexpr int kPlaceTries = 40;              // the section's last game row looked for, for the log
bool g_row_off = false;                      // no row this session (said once)
int64_t g_row_group = -1, g_row_entry = -1;
int g_row_shown = kTrainingDefault;          // the value the row holds
std::string g_row_built;                     // the texts it was made with
int g_place_tries = 0;
int g_row_serial = 0;                        // +1 at each row made (row_serial: the Drive Impact Sonar row follows it)
std::atomic<int> g_row_in{ -1 };             // a value the player gave the row (on_value), taken by the next frame; -1 none

// For the log: the game row the placed one comes under (the section's last row of the game's), once found
void row_place_log() {
    if (g_place_tries >= kPlaceTries) return;
    Obj* om = api().get_managed_singleton("app.OptionManager");
    Obj* sec = alive(om) ? call_obj(om, "FindGroupUnit", { arg_i32(kSectionBasicSound) }) : nullptr;
    Obj* kids = alive(sec) ? call_obj(sec, "get_ChildUnits") : nullptr;
    int32_t last = -1;
    for (int i = list_count(kids) - 1; i >= 0 && last < 0; --i) {
        Obj* st = call_obj(list_item(kids, i), "get_Setting");
        int32_t tid = 0;
        if (alive(st) && get_i32(st, "TypeId", tid) && tid > 0 && tid < kTidOursFrom) last = tid;
    }
    if (last < 0) {
        if (++g_place_tries == kPlaceTries) logf("music volume: the Training row's section (Audio, %d) not read (%d looks): its place not checked", kSectionBasicSound, kPlaceTries);
        return;
    }
    g_place_tries = kPlaceTries;
    if (last == kTidBattleHub) logf("music volume: the Training row comes right under the game's Battle Hub row (%d, the section's last)", last);
    else logf("music volume: the Training row comes at the end of Basic Sound Settings, under the game's row %d (NOT the Battle Hub row %d)", last, kTidBattleHub);
}
// The row made again (the old one removed first). False: the core refused (why).
bool row_make(const std::string& title, const std::string& desc, const char** why) {
    const SF6CoreAPI* a = A();
    if (g_row_group >= 0) a->opt_remove_group(C(), g_row_group);
    g_row_group = g_row_entry = -1;
    g_row_built.clear();
    g_row_group = a->opt_group(C(), "slots.training_music", "Slots Loader", "");
    if (g_row_group < 0) { *why = "opt_group refused"; return false; }
    SF6CoreOptEntryDesc d{};
    d.struct_size = sizeof d;
    d.kind = SF6CORE_OPT_SLIDER; d.key = "training_music"; d.title = title.c_str(); d.desc = desc.c_str();
    d.min_val = 0; d.max_val = kTrainingMax; d.value = clamp_training(g_file.training);
    g_row_entry = a->opt_entry(C(), g_row_group, &d);
    if (g_row_entry < 0) { *why = "opt_entry refused"; return false; }
    if (a->opt_group_place(C(), g_row_group, kTabAudio, kSectionBasicSound) != SF6CORE_OK) { *why = "opt_group_place refused"; return false; }
    a->opt_rebuild(C());
    a->opt_ensure_built(C());
    g_row_shown = static_cast<int>(d.value);
    g_row_built = title + "\x1d" + desc;
    ++g_row_serial;
    return true;
}
void row_frame() {
    if (g_row_off || g_frame % kRowEvery != 11) return;
    const SF6CoreAPI* a = A();
    const char* off = !a || !C() ? "no core"
                    : !SF6CORE_HAS(a, opt_group_place) || !SF6CORE_HAS(a, opt_set_value) ? "the core has no opt_set_value (older than 0.9.8)"
                    : !menus::shown(menus::TrainingMusicRow) ? "left out (settings.json)" : nullptr;
    if (off) {
        g_row_off = true;
        logf("music volume: no Training Music Volume row (%s); the file's \"training\" still applies", off);
        return;
    }
    if (a->opt_window_open()) return;                             // never under the player's hands in the core's window
    row_place_log();
    const std::string title = words::trf(words::W::MusicTrainingRow, { words::game(words::G::MusicVolume) });
    const std::string desc = words::tr(words::W::MusicTrainingDesc);
    if (title + "\x1d" + desc != g_row_built) {
        const bool had = g_row_entry >= 0;
        const char* why = nullptr;
        if (!row_make(title, desc, &why)) {
            if (g_row_group >= 0) a->opt_remove_group(C(), g_row_group);
            g_row_group = g_row_entry = -1;
            g_row_off = true;
            logf("music volume: no Training Music Volume row (%s)", why);
            return;
        }
        logf("music volume: the Training Music Volume row %s in Options > Audio (tab %d, section %d), value %d: \"%s\"", had ? "made again" : "placed",
             kTabAudio, kSectionBasicSound, g_row_shown, title.c_str());
        return;
    }
    const int want = clamp_training(g_file.training);              // (the file edited by hand)
    if (g_row_entry >= 0 && want != g_row_shown && a->opt_set_value(C(), g_row_entry, want) == SF6CORE_OK) g_row_shown = want;
}
// The player moved the row: the file's "training" written, heard at once in Training
void row_value_frame() {
    const int in = g_row_in.exchange(-1);
    if (in < 0) return;
    const int v = clamp_training(in);
    if (v == g_row_shown) return;
    g_row_shown = v;
    reload_if_changed("before writing the Training row's value");
    g_file.training = v;
    save_file("the Training Music Volume row");
    const std::string done = g_training ? apply(false) : std::string("not in Training: nothing changes now");
    logf("music volume: Training Music Volume %d: %s", v, done.c_str());
}

DWORD g_game_tid = 0;
TD* t_wait = nullptr;
TD* t_param = nullptr;                       // app.UIFlowMusicPlayer.Param
std::string g_param_field;                   // Wait's field holding the param ("" not found: the UIFlowManager's handles)
bool g_param_looked = false;
Method* m_fm_active = nullptr;

Obj* wait_obj() {
    Obj* w = reinterpret_cast<Obj*>(g_wait_obj.load());
    return alive(w) && w->get_type_definition() == t_wait ? w : nullptr;
}
Obj* param_now() {
    if (!t_param) return nullptr;
    Obj* w = wait_obj();
    if (w && !g_param_looked) {
        g_param_looked = true;
        each_field(w->get_type_definition(), [&](API::Field* f) {
            if (!g_param_field.empty()) return;
            Obj* v = ref_of(w, f);
            if (v && v->get_type_definition() == t_param) g_param_field = f->get_name();
        });
        logf("music volume: the Music Player's param from %s", g_param_field.empty() ? "the UIFlowManager's handles (not a field of Wait)"
                                                                                       : ("Wait." + g_param_field).c_str());
    }
    if (w && !g_param_field.empty()) {
        Obj* p = get_obj(w, g_param_field.c_str());
        if (alive(p) && p->get_type_definition() == t_param) return p;
    }
    auto* fm = api().get_managed_singleton("app.UIFlowManager");   // replay_music.cpp running()
    Obj* hs = fm ? get_obj(fm, "_Handles") : nullptr;
    for (int i = 0, n = list_count(hs); i < n; ++i) {
        Obj* h = list_item(hs, i);
        Obj* p = h ? get_obj(h, "<Param>k__BackingField") : nullptr;
        if (!p || p->get_type_definition() != t_param || !m_fm_active) continue;
        const Ret r = call(m_fm_active, nullptr, { arg_obj(h) });
        if (!r.exception_thrown && (r.dword & 0xFF)) return p;
    }
    return nullptr;
}

// The keys: pad bits (via.hid.GamePadButton) and the keyboard keys the game binds (its symbols: "<ICON KeyT>" = the key at
// QWERTY T's place, the game reads places; named keys by virtual key)
struct Pad { bool init = false; Method* merged = nullptr; Method* button = nullptr; uint32_t y = 0, b = 0, a = 0, l = 0, r = 0, el = 0, er = 0, u = 0, d = 0, eu = 0, ed = 0, l2 = 0, r2 = 0; };
Pad g_pad;
struct KbKey { std::vector<unsigned> scans; std::vector<int> vks; };
KbKey kb_y, kb_back, kb_left, kb_right, kb_up, kb_down, kb_decide, kb_l2, kb_r2;
Method* m_symbol = nullptr;

std::string symbol_of(int id, int mode) {
    auto* gm = api().get_managed_singleton("app.InputGuideManager");
    if (!gm) return {};
    if (!m_symbol) m_symbol = method_of(gm->get_type_definition(), "GetSymbolText(app.InputAssign.Digital.Id, app.InputGuideMode, System.Int32, app.EConfigInputType)", 4);
    return m_symbol ? str(call_obj(m_symbol, gm, { arg_i32(id), arg_i32(mode), arg_i32(0), arg_i32(0) })) : std::string();
}
// labels: the symbol names the key by its label on the player's layout (the game writes "<ICON KeyW>" for the key labelled W: the
// AZERTY key at QWERTY Z's place), so a letter is that virtual key; else (the older readings above) the key at QWERTY's place
KbKey kb_of(const std::string& sym, bool labels = false) {
    static const struct { const char* name; int vk; } named[] = {
        { "Esc", VK_ESCAPE }, { "Enter", VK_RETURN }, { "NumEnter", VK_RETURN }, { "Tab", VK_TAB }, { "BS", VK_BACK }, { "Space", VK_SPACE },
        { "ArrowU", VK_UP }, { "ArrowD", VK_DOWN }, { "ArrowL", VK_LEFT }, { "ArrowR", VK_RIGHT }, { "Shift", VK_SHIFT }, { "Ctrl", VK_CONTROL },
        { "Alt", VK_MENU }, { "Del", VK_DELETE }, { "Ins", VK_INSERT }, { "Home", VK_HOME }, { "End", VK_END }, { "PgUp", VK_PRIOR }, { "PgDn", VK_NEXT },
    };
    static const char* rows[] = { "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM" };
    static const unsigned base[] = { 0x10, 0x1E, 0x2C };
    KbKey k;
    const std::string tag = "<ICON Key";
    for (size_t at = sym.find(tag); at != std::string::npos; at = sym.find(tag, at + 1)) {
        const size_t end = sym.find('>', at);
        if (end == std::string::npos) break;
        const std::string n = sym.substr(at + tag.size(), end - at - tag.size());
        if (n.size() == 1) {
            const char c = static_cast<char>(toupper(static_cast<unsigned char>(n[0])));
            if (labels) { if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) k.vks.push_back(c); continue; }
            for (int r = 0; r < 3; ++r)
                for (const char* p = rows[r]; *p; ++p)
                    if (*p == c) k.scans.push_back(base[r] + static_cast<unsigned>(p - rows[r]));
            if (c >= '1' && c <= '9') k.scans.push_back(0x02 + static_cast<unsigned>(c - '1'));
            if (c == '0') k.scans.push_back(0x0B);
        } else {
            for (const auto& x : named) if (n == x.name) k.vks.push_back(x.vk);
        }
    }
    return k;
}
bool kb_held(const KbKey& k) {
    for (unsigned sc : k.scans) {
        const UINT vk = MapVirtualKeyW(sc, MAPVK_VSC_TO_VK);
        if (vk && (GetAsyncKeyState(static_cast<int>(vk)) & 0x8000)) return true;
    }
    for (int vk : k.vks) if (GetAsyncKeyState(vk) & 0x8000) return true;
    return false;
}
bool game_in_front() {
    HWND w = GetForegroundWindow();
    DWORD pid = 0;
    if (w) GetWindowThreadProcessId(w, &pid);
    return pid == GetCurrentProcessId();
}
bool g_bindings_said = false;
void read_bindings(const char* why) {
    const std::string ky = symbol_of(kIdYMenus, kModeKeyboard);
    kb_y = kb_of(ky);
    if (kb_y.scans.empty() && kb_y.vks.empty()) kb_y.scans.push_back(0x14);   // T's place, the game's default for the menus' Y
    kb_back = kb_of(symbol_of(kIdCancel, kModeKeyboard));
    kb_back.vks.push_back(VK_ESCAPE);
    kb_left = kb_of(symbol_of(kIdLeft, kModeKeyboard));
    kb_left.vks.push_back(VK_LEFT);
    kb_right = kb_of(symbol_of(kIdRight, kModeKeyboard));
    kb_right.vks.push_back(VK_RIGHT);
    kb_up = kb_of(symbol_of(kIdUp, kModeKeyboard));
    kb_up.vks.push_back(VK_UP);
    kb_down = kb_of(symbol_of(kIdDown, kModeKeyboard));
    kb_down.vks.push_back(VK_DOWN);
    kb_decide = kb_of(symbol_of(kIdDecide, kModeKeyboard));
    kb_decide.vks.push_back(VK_RETURN);
    const std::string kl2 = symbol_of(kIdChildTabL, kModeKeyboard), kr2 = symbol_of(kIdChildTabR, kModeKeyboard);
    kb_l2 = kb_of(kl2, true);
    if (kb_l2.vks.empty()) kb_l2.vks.push_back('W');
    kb_r2 = kb_of(kr2, true);
    if (kb_r2.vks.empty()) kb_r2.vks.push_back('C');
    auto scans = [](const KbKey& k) { std::string s; for (unsigned x : k.scans) { char b[12]; snprintf(b, sizeof b, " 0x%X", x); s += b; } return s; };
    if (g_bindings_said && !g_log) return;
    g_bindings_said = true;
    logf("music volume: keys (%s): Y = pad Y (bit %u) or the keyboard key at scan%s (symbol \"%s\"); Left / Right: pad bits %u+%u / %u+%u, "
         "arrows, scan%s / scan%s; Back: pad B (bit %u), Esc, scan%s; L2 / R2: pad bits %u / %u, keyboard \"%s\" / \"%s\" (virtual key %d / %d)", why, g_pad.y,
         scans(kb_y).c_str(), ky.c_str(), g_pad.l, g_pad.el, g_pad.r, g_pad.er, scans(kb_left).c_str(), scans(kb_right).c_str(), g_pad.b,
         scans(kb_back).c_str(), g_pad.l2, g_pad.r2, kl2.c_str(), kr2.c_str(), kb_l2.vks.empty() ? 0 : kb_l2.vks[0], kb_r2.vks.empty() ? 0 : kb_r2.vks[0]);
}
struct Keys {
    bool y_pad = false, y_kb = false, left = false, right = false, up = false, down = false, back = false, decide = false, l2 = false, r2 = false;
    bool y() const { return y_pad || y_kb; }
    bool any() const { return y() || left || right || up || down || back || decide || l2 || r2; }
};
Keys read_keys() {
    Keys k;
    if (!g_pad.init) {
        g_pad.init = true;
        if (TD* t = api().tdb()->find_type("via.hid.GamePad")) g_pad.merged = method_of(t, "get_MergedDevice", 0);
        if (TD* b = api().tdb()->find_type("via.hid.GamePadButton")) {
            auto bit = [&](const char* f, uint32_t fb) { auto* x = b->find_field(f); return x ? static_cast<uint32_t>(x->get_data<int32_t>(nullptr)) : fb; };
            g_pad.y = bit("RUp", 16); g_pad.b = bit("RRight", 128); g_pad.a = bit("RDown", 32);
            g_pad.l = bit("LLeft", 4); g_pad.r = bit("LRight", 8); g_pad.el = bit("EmuLleft", 0); g_pad.er = bit("EmuLright", 0);
            g_pad.u = bit("LUp", 1); g_pad.d = bit("LDown", 2); g_pad.eu = bit("EmuLup", 0); g_pad.ed = bit("EmuLdown", 0);
            g_pad.l2 = bit("LTrigBottom", 512); g_pad.r2 = bit("RTrigBottom", 2048);
        }
    }
    uint32_t pad = 0;
    void* s = api().get_native_singleton("via.hid.GamePad");
    if (Obj* dev = (s && g_pad.merged) ? call_obj(g_pad.merged, reinterpret_cast<Obj*>(s)) : nullptr) {
        if (!g_pad.button) g_pad.button = method_of(dev->get_type_definition(), "get_Button", 0);
        const Ret r = g_pad.button ? call(g_pad.button, dev) : Ret{};
        if (g_pad.button && !r.exception_thrown) pad = r.dword;
    }
    k.y_pad = (pad & g_pad.y) != 0;
    k.left = (pad & g_pad.l) || (g_pad.el && (pad & g_pad.el));
    k.right = (pad & g_pad.r) || (g_pad.er && (pad & g_pad.er));
    k.up = (pad & g_pad.u) || (g_pad.eu && (pad & g_pad.eu));
    k.down = (pad & g_pad.d) || (g_pad.ed && (pad & g_pad.ed));
    k.back = (pad & g_pad.b) != 0;
    k.decide = (pad & g_pad.a) != 0;
    k.l2 = (pad & g_pad.l2) != 0;
    k.r2 = (pad & g_pad.r2) != 0;
    if (game_in_front()) {
        k.y_kb = kb_held(kb_y);
        k.left = k.left || kb_held(kb_left);
        k.right = k.right || kb_held(kb_right);
        k.up = k.up || kb_held(kb_up);
        k.down = k.down || kb_held(kb_down);
        k.back = k.back || kb_held(kb_back);
        k.decide = k.decide || kb_held(kb_decide);
        k.l2 = k.l2 || kb_held(kb_l2);
        k.r2 = k.r2 || kb_held(kb_r2);
    }
    return k;
}

// The Digital ids the Music Player's tab binds now: the Wait state's input object, the ids in it and in the elements of the
// lists it holds (read only; how it holds them is logged once)
TD* t_digital = nullptr;                     // app.InputAssign.Digital.Id
std::map<int32_t, std::string> g_digital_names;
std::string digital_name(int32_t id) {
    if (g_digital_names.empty() && t_digital)
        for (API::Field* f : t_digital->get_fields())
            if (f && f->is_static() && f->get_type() == t_digital) g_digital_names[f->get_data<int32_t>(nullptr)] = f->get_name();
    auto it = g_digital_names.find(id);
    char b[24];
    snprintf(b, sizeof b, "0x%X", static_cast<unsigned>(id));
    return it != g_digital_names.end() ? it->second + " (" + b + ")" : std::string(b);
}
// What the player sees and does on the Music Player
struct Player {
    bool up = false;
    bool diag_done = false;                   // this session: the screen's keys and param logged once
    bool detail_dumped = false;               // this session: the panel's controls logged once
    Keys prev;
    uint32_t held_l = 0, held_r = 0;
    uint32_t decide_frame = 0;
    std::set<std::string> refused_logged;     // one line per reason and title
    // the volume mode
    bool mode = false;
    uint32_t key = 0;
    std::string title;                        // the panel's title when it started
    int pct = kDefault;
    bool dirty = false;
    uintptr_t text = 0;                       // the line showing it (an address, checked alive each frame)
    std::string text_what, text_orig, written;   // written: the last line put there by this
    uint32_t rewrites = 0;
    uintptr_t agent = 0;
    bool block_before = false, blocked = false;
    bool give_back = false;                   // left: the input given back once every key of ours is up
};
Player P;
std::map<std::string, uint32_t> g_learnt;     // panel title -> the track the game started from that row
std::map<std::string, uint32_t> g_merged;     // list field -> its count when its tracks were put in the file (this language)
uint32_t g_merged_lang = 0xFFFFFFFFu;

Obj* agent_now(Obj** cm_out) {
    void* buf[2] = {};
    const uint32_t n = A()->ui_agents(kGui, buf, 2);
    for (uint32_t i = 0; i < n && i < 2; ++i) {
        Obj* ag = static_cast<Obj*>(buf[i]);
        Obj* go = ag ? call_obj(ag, "get_GameObject") : nullptr;
        bool ok = false;
        const bool drawn = go && call_bool(go, "get_DrawSelf", {}, &ok) && ok;
        Obj* cm = drawn ? call_obj(ag, "get_ControlMain") : nullptr;
        if (cm && shown(cm)) { if (cm_out) *cm_out = cm; return ag; }
    }
    return nullptr;
}
Obj* detail_title(Obj* cm) {
    void* det = A()->ui_find_cached(cm, kDetail);
    return det ? static_cast<Obj*>(A()->ui_find_child(det, kTitle, 2)) : nullptr;
}
int selected_index(Obj* cm) {
    void* item = A()->ui_find_cached(cm, kItem);
    Obj* list = item ? call_obj(static_cast<Obj*>(item), "get_Parent") : nullptr;
    if (!list) return -1;
    const Ret r = call(list, "get_SelectedIndex");
    return r.exception_thrown ? -1 : static_cast<int32_t>(r.dword);
}

// The catalogue by number: the param's Dictionary<UInt32, record> (BGMList), its record of a number (nullptr: not a number of it)
struct Dict { Obj* d = nullptr; Method* has = nullptr; Method* get = nullptr; std::string field; };
Dict dict_of(Obj* param) {
    Dict out;
    if (!param) return out;
    each_field(param->get_type_definition(), [&](API::Field* f) {
        if (out.d) return;
        Obj* v = ref_of(param, f);
        if (!v || type_name(v).rfind("System.Collections.Generic.Dictionary`2<System.UInt32,", 0) != 0) return;
        TD* td = v->get_type_definition();
        Method* has = method_of(td, "ContainsKey", 1);
        Method* get = method_of(td, "get_Item", 1);
        if (has && get) out = Dict{ v, has, get, f->get_name() };
    });
    return out;
}
Obj* dict_record(const Dict& d, uint32_t key) {
    if (!d.d || !key) return nullptr;
    void* a = reinterpret_cast<void*>(static_cast<uintptr_t>(key));
    const Ret h = call(d.has, d.d, { a });
    if (h.exception_thrown || !(h.byte & 1)) return nullptr;
    Obj* r = call_obj(d.get, d.d, { a });
    return alive(r) ? record_of(r) : nullptr;
}
// A list element's records: the element itself when it holds a ManageId, else the records of its object fields and of its UInt32 /
// Int32 fields that are numbers of the catalogue, each with the field it came from (06/12: the Music Player's DisplayBgmList holds
// app.UIFlowMusicPlayer.BgmInfo objects, with no ManageId of their own nor in an object they hold: the first build found no list)
struct ElemRec { Obj* rec = nullptr; std::string field; };
std::vector<ElemRec> elem_records(Obj* list, int i, const Dict& d) {
    std::vector<ElemRec> out;
    Elem e = list_elem(list, i);
    if (!e.ok) return out;
    void* base = nullptr;
    TD* td = nullptr;
    const bool vt = e.obj == nullptr;
    if (e.obj) {
        if (!alive(e.obj)) return out;
        uint32_t id = 0;
        if (get_u32(e.obj, "ManageId", id) && id) { out.push_back({ e.obj, "" }); return out; }
        base = e.obj;
        td = e.obj->get_type_definition();
    } else {
        if (e.vt->get_valuetype_size() > e.ret.bytes.size()) return out;
        base = e.ret.bytes.data();
        td = e.vt;
    }
    int seen = 0;
    each_field(td, [&](API::Field* f) {
        if (++seen > 48) return;
        TD* ft = f->get_type();
        void* p = ft ? f->get_data_raw(base, vt) : nullptr;
        if (!p) return;
        if (!ft->is_valuetype()) {
            Obj* o = *reinterpret_cast<Obj**>(p);
            if (Obj* r = alive(o) ? record_of(o) : nullptr) out.push_back({ r, f->get_name() });
            return;
        }
        const std::string n = tname(ft);
        if (n != "System.UInt32" && n != "System.Int32") return;
        uint32_t v = 0;
        std::memcpy(&v, p, 4);
        if (Obj* r = dict_record(d, v)) out.push_back({ r, f->get_name() });
    });
    return out;
}
// An element's fields and values, for the log
std::string elem_dump(Obj* list, int i) {
    Elem e = list_elem(list, i);
    if (!e.ok) return "not read";
    void* base = nullptr;
    TD* td = nullptr;
    const bool vt = e.obj == nullptr;
    std::string s;
    if (e.obj) {
        if (!alive(e.obj)) return "a dead object";
        base = e.obj;
        td = e.obj->get_type_definition();
        s = type_name(e.obj) + " (an object): ";
    } else {
        s = tname(e.vt) + " (" + std::to_string(e.vt->get_valuetype_size()) + " bytes): ";
        if (e.vt->get_valuetype_size() > e.ret.bytes.size()) return s + "too big";
        base = e.ret.bytes.data();
        td = e.vt;
    }
    int seen = 0;
    each_field(td, [&](API::Field* f) {
        if (++seen > 48) return;
        TD* ft = f->get_type();
        void* p = ft ? f->get_data_raw(base, vt) : nullptr;
        s += std::string(f->get_name()) + " " + tname(ft);
        if (p && ft->is_valuetype()) {
            const uint32_t sz = ft->get_valuetype_size();
            if (sz == 1) s += " = " + std::to_string(*static_cast<uint8_t*>(p));
            else if (sz == 4) { uint32_t v = 0; std::memcpy(&v, p, 4); s += " = " + std::to_string(v); }
        } else if (p) {
            Obj* o = *reinterpret_cast<Obj**>(p);
            s += alive(o) ? " = " + type_name(o) : " = null";
        }
        s += "; ";
    });
    return s;
}
// The record of an element when one field is known (the one a focus matched), else the first found
std::string g_elem_field;                     // the struct field a focus matched by its title ("" none yet)
Obj* elem_record(Obj* list, int i, const Dict& d) {
    const auto rs = elem_records(list, i, d);
    for (const ElemRec& r : rs)
        if (r.field == g_elem_field) return r.rec;
    return rs.empty() ? nullptr : rs.front().rec;
}

// The param's lists of tracks (fields whose elements give a record with a ManageId)
struct Cand { std::string field; Obj* list = nullptr; int n = 0; std::string via; };
std::vector<Cand> candidates(Obj* param, const Dict& d) {
    std::vector<Cand> out;
    if (!param) return out;
    each_field(param->get_type_definition(), [&](API::Field* f) {
        Obj* v = ref_of(param, f);
        if (!v || !is_list(v)) return;
        const int n = count_of(v);
        if (n <= 0) return;
        for (int i = 0; i < std::min(n, 3); ++i) {
            const auto rs = elem_records(v, i, d);
            if (!rs.empty()) { out.push_back({ f->get_name(), v, n, rs.front().field }); return; }
        }
    });
    return out;
}
void dump_param(Obj* param) {
    if (!param) { logf("music volume: diag: no Music Player param found"); return; }
    std::string s;
    int k = 0;
    each_field(param->get_type_definition(), [&](API::Field* f) {
        if (++k > 80) return;
        TD* ft = f->get_type();
        s += std::string(f->get_name()) + " +0x" + [&] { char b[12]; snprintf(b, sizeof b, "%X", f->get_offset_from_base()); return std::string(b); }() + " " + tname(ft);
        if (Obj* v = ref_of(param, f)) {
            if (is_list(v)) s += " [" + std::to_string(count_of(v)) + "]";
            else if (type_name(v) != tname(ft)) s += " = " + type_name(v);
        }
        s += "; ";
    });
    logf("music volume: diag: %s fields: %s", type_name(param).c_str(), s.c_str());
}
void dump_detail(Obj* cm) {
    void* det = A()->ui_find_cached(cm, kDetail);
    if (!det) { logf("music volume: diag: no %s under the Music Player", kDetail); return; }
    std::string s;
    int n = 0;
    struct W { Obj* c; int depth; };
    std::vector<W> st{ { static_cast<Obj*>(det), 0 } };
    while (!st.empty() && n < 48) {
        W w = st.back();
        st.pop_back();
        ++n;
        const std::string ty = type_name(w.c);
        s += std::string(static_cast<size_t>(w.depth), '.') + str(call_obj(w.c, "get_Name")) + " " + ty + (shown(w.c) ? " shown" : " hidden");
        if (ty == "via.gui.Text") s += " \"" + msg_of(w.c) + "\"";
        s += "; ";
        if (w.depth < 5) {
            std::vector<Obj*> kids;
            int g = 0;
            for (Obj* c = call_obj(w.c, "get_Child"); c && g < 24; c = call_obj(c, "get_Next"), ++g) kids.push_back(c);
            for (auto it = kids.rbegin(); it != kids.rend(); ++it) st.push_back({ *it, w.depth + 1 });
        }
    }
    logf("music volume: diag: the panel: %s", s.c_str());
}
void log_keys_of_screen() {
    static const struct { int id; const char* what; } ids[] = {
        { 0xCC, "play mode" }, { 0xAC, "UIEditPlayList" }, { 0xAD, "UIMusicSetting" }, { 0x12D, "UIMusicSettingTraining" }, { 0x56, "UISort" },
        { kIdDecide, "decide" }, { kIdCancel, "cancel" }, { kIdYMenus, "the menus' Y" }, { 306, "UIOptionExtraButton" }, { kIdLeft, "left" }, { kIdRight, "right" },
    };
    std::string s;
    for (const auto& x : ids)
        s += digital_name(x.id) + " " + x.what + ": pad \"" + symbol_of(x.id, kModeGamepad) + "\" key \"" + symbol_of(x.id, kModeKeyboard) + "\"; ";
    logf("music volume: diag: the game's keys of the Music Player's ids: %s", s.c_str());
}

// The tracks of the param's lists into the file: every track the Music Player lists, its title in the game's language
void merge_tracks(Obj* param) {
    if (g_merged_lang != words::version()) { g_merged.clear(); g_merged_lang = words::version(); }
    reload_if_changed("the Music Player's visit");
    bool changed = false;
    size_t added = 0;
    const Dict d = dict_of(param);
    for (const Cand& c : candidates(param, d)) {
        auto it = g_merged.find(c.field);
        if (it != g_merged.end() && it->second == static_cast<uint32_t>(c.n)) continue;
        g_merged[c.field] = static_cast<uint32_t>(c.n);
        for (int i = 0; i < std::min(c.n, 4000); ++i) {
            Obj* rec = elem_record(c.list, i, d);
            uint32_t id = 0;
            if (!rec || !get_u32(rec, "ManageId", id) || !id) continue;
            const std::string title = record_title(rec);
            auto t = g_file.tracks.find(id);
            if (t == g_file.tracks.end()) { g_file.tracks[id] = Track{ title, kDefault }; changed = true; ++added; }
            else if (!title.empty() && t->second.title != title) { t->second.title = title; changed = true; }
        }
        logf("music volume: the Music Player's list %s: %d track(s)%s%s", c.field.c_str(), c.n, c.via.empty() ? "" : (" (records from ." + c.via + ")").c_str(),
             d.d ? (", the catalogue " + d.field).c_str() : ", no catalogue");
    }
    if (changed) save_file(added ? "tracks of the Music Player added" : "titles in the game's language");
}

// The focused track: false when it cannot be told (logged once per title)
struct Focus { uint32_t key = 0; std::string how; };
bool resolve_focus(Obj* cm, const std::string& title, Focus& out) {
    const int sel = selected_index(cm);
    Obj* param = param_now();
    const Dict d = dict_of(param);
    std::string tried;
    for (const Cand& c : candidates(param, d)) {
        if (sel >= 0 && sel < c.n) {
            for (const ElemRec& r : elem_records(c.list, sel, d)) {
                const std::string t = record_title(r.rec);
                uint32_t id = 0;
                if (get_u32(r.rec, "ManageId", id) && id && t == title) {
                    if (!r.field.empty() && g_elem_field != r.field) {
                        g_elem_field = r.field;
                        logf("music volume: the list %s's elements: their track from .%s (its title matched the panel's)", c.field.c_str(), r.field.c_str());
                    }
                    out = { id, "the list " + c.field + "[" + std::to_string(sel) + "]" + (r.field.empty() ? "" : "." + r.field) };
                    return true;
                }
                tried += c.field + "[" + std::to_string(sel) + "]" + (r.field.empty() ? "" : "." + r.field) + " = " + std::to_string(id) + " \"" + t + "\"; ";
            }
        }
        uint32_t found = 0;
        int hits = 0;
        for (int i = 0; i < std::min(c.n, 4000) && hits < 2; ++i) {
            Obj* rec = elem_record(c.list, i, d);
            uint32_t id = 0;
            if (rec && get_u32(rec, "ManageId", id) && id && record_title(rec) == title && id != found) { found = id; ++hits; }
        }
        if (hits == 1) { out = { found, "the title in the list " + c.field }; return true; }
        tried += c.field + ": " + std::to_string(hits) + " track(s) of that title; ";
    }
    if (auto it = g_learnt.find(title); it != g_learnt.end()) { out = { it->second, "the track the game started from that row" }; return true; }
    const std::string once = "focus|" + title;
    if (P.refused_logged.insert(once).second) {
        logf("music volume: Y refused: the focused track's number not found (panel \"%s\", SelectedIndex %d, param %s, catalogue %s; %s). Play it once "
             "(confirm) and press Y again.", title.c_str(), sel, param ? "found" : "NOT found", d.d ? d.field.c_str() : "not found",
             tried.empty() ? "no list of tracks in the param" : tried.c_str());
        if (param) {
            dump_param(param);
            each_field(param->get_type_definition(), [&](API::Field* f) {
                Obj* v = ref_of(param, f);
                if (v && is_list(v) && sel >= 0 && sel < count_of(v))
                    logf("music volume: diag: %s[%d]: %s", f->get_name(), sel, elem_dump(v, sel).c_str());
            });
        }
    }
    return false;
}

// The line showing the volume: the panel's series line, else its game title line, else another text of the panel shown now
Obj* text_now() {
    Obj* t = reinterpret_cast<Obj*>(P.text);
    return alive(t) ? t : nullptr;
}
Obj* pick_text(Obj* cm, std::string& what) {
    Obj* title = detail_title(cm);                 // never the track's title: music_titles.cpp drives it, and it says the mode's track
    if (Obj* param = param_now()) {
        for (const char* f : { "logoTitleSeries", "logoTitleName" }) {
            Obj* t = get_obj(param, f);
            if (alive(t) && t != title && type_name(t) == "via.gui.Text" && shown(t)) { what = std::string("the param's ") + f; return t; }
        }
    }
    void* det = A()->ui_find_cached(cm, kDetail);
    struct W { Obj* c; int depth; };
    std::vector<W> st;
    if (det) st.push_back({ static_cast<Obj*>(det), 0 });
    int n = 0;
    while (!st.empty() && n++ < 64) {
        W w = st.back();
        st.pop_back();
        if (w.c != title && type_name(w.c) == "via.gui.Text" && shown(w.c) && !msg_of(w.c).empty()) {
            what = "the panel's " + str(call_obj(w.c, "get_Name"));
            return w.c;
        }
        if (w.depth < 5) {
            int g = 0;
            for (Obj* c = call_obj(w.c, "get_Child"); c && g < 24; c = call_obj(c, "get_Next"), ++g) st.push_back({ c, w.depth + 1 });
        }
    }
    return nullptr;
}
std::string line_for(int pct) {
    return words::trf(words::W::MusicVolumeValue, { words::game(words::G::MusicVolume), std::to_string(pct) });
}
void show_line() {
    Obj* t = text_now();
    if (!t || P.rewrites >= 30) return;                  // 30 rewrites: a line the game drives itself, left to it
    const std::string want = line_for(P.pct);
    const std::string now = msg_of(t);
    if (!P.written.empty() && now != P.written) {        // the game wrote it meanwhile: that is what goes back
        ++P.rewrites;
        if (P.rewrites == 1 || P.rewrites == 30)
            logf("music volume: the game rewrote %s (\"%s\"): %s (%u)", P.text_what.c_str(), now.c_str(),
                 P.rewrites >= 30 ? "left to the game from now on" : "ours put back", P.rewrites);
        P.text_orig = now;
        if (P.rewrites >= 30) { namescroll::release(t); return; }
    }
    if (now != want) {
        namescroll::release(t);
        ui::set_text(t, want.c_str());
    }
    P.written = want;
    namescroll::drive(t);
}

void give_back_input(const char* why) {
    Obj* ag = reinterpret_cast<Obj*>(P.agent);
    if (P.blocked && alive(ag)) A()->ui_set_block_input(C(), ag, P.block_before ? 1 : 0);
    const uint32_t skipped = g_skipped.exchange(0);
    g_skip.store(false);
    logf("music volume: the Music Player's input given back (%s; %u frame(s) of its Wait skipped)", why, skipped);
    P.blocked = false;
    P.give_back = false;
    P.agent = 0;
}
void leave(const char* why, bool screen_gone) {
    if (!P.mode) return;
    P.mode = false;
    if (Obj* t = text_now()) {
        namescroll::release(t);
        if (P.rewrites < 30) ui::set_text(t, P.text_orig.c_str());
    }
    P.text = 0;
    P.written.clear();
    if (P.dirty) {
        reload_if_changed("before writing");
        Track& tr = g_file.tracks[P.key];
        tr.volume = P.pct;
        if (tr.title.empty()) tr.title = P.title;
        save_file("a track's volume set in the Music Player");
    }
    logf("music volume: volume mode off (%s): \"%s\" (%u) at %d %%", why, P.title.c_str(), P.key, P.pct);
    P.give_back = true;
    if (screen_gone) give_back_input("the Music Player is not waiting any more");
}
// The Music Player's tab shown: param.partsTab's SelectedIndex (0 = All, 1.. = the playlists); -1 not read
int shown_tab() {
    Obj* param = param_now();
    Obj* tabs = param ? get_obj(param, "partsTab") : nullptr;
    if (!alive(tabs)) return -1;
    const Ret r = call(tabs, "get_SelectedIndex");
    return r.exception_thrown ? -1 : static_cast<int32_t>(r.dword);
}
void enter(Obj* cm, Obj* agent, const Keys&, bool any_tab = false) {
    Obj* tt = detail_title(cm);
    const std::string title = msg_of(tt);
    if (title.empty()) { logf("music volume: Y refused: the panel shows no title"); return; }
    // only on the "All" tab (the tab list's first): a playlist tab binds the game's Edit Playlist to that very button (pad Y, T),
    // seen 06/12: the first build took it there. A tab not read: refused (the game's key is never taken).
    const int tab = shown_tab();
    if (tab != 0 && !any_tab) {   // L2 / R2 (any_tab): the game gives them no use on any tab
        if (P.refused_logged.insert("tab|" + std::to_string(tab)).second)
            logf("music volume: Y left to the game: %s", tab < 0 ? "the tab shown not read (param.partsTab)" : ("tab " + std::to_string(tab) + " shown (a playlist: the game's Edit Playlist)").c_str());
        return;
    }
    Focus fo;
    if (!resolve_focus(cm, title, fo)) return;
    reload_if_changed("Y in the Music Player");
    P.mode = true;
    P.key = fo.key;
    P.title = title;
    P.pct = volume_of(g_file, fo.key);
    P.dirty = false;
    P.rewrites = 0;
    P.written.clear();
    std::string what;
    Obj* t = pick_text(cm, what);
    P.text = reinterpret_cast<uintptr_t>(t);
    P.text_what = t ? what : "nothing";
    P.text_orig = t ? msg_of(t) : std::string();
    if (!P.detail_dumped || !t) { P.detail_dumped = true; dump_detail(cm); }
    // the game's input: blocked on the screen's agent, its Wait skipped
    if (!P.blocked) {
        bool before = false;
        get_bool(agent, "<BlockInput>k__BackingField", before);
        P.block_before = before;
        P.agent = reinterpret_cast<uintptr_t>(agent);
        P.blocked = A()->ui_set_block_input(C(), agent, 1) == SF6CORE_OK;
        g_skipped.store(0);
        g_skip.store(true);
    }
    P.give_back = false;
    show_line();
    logf("music volume: volume mode on: \"%s\" (%u, from %s) at %d %%, shown on %s (\"%s\"); the screen's input: agent %s, Wait.OnUpdate %s; "
         "the playing track: %u", title.c_str(), fo.key, fo.how.c_str(), P.pct, P.text_what.c_str(), P.text_orig.c_str(),
         P.blocked ? "blocked" : "NOT blocked", g_skip_ok.load() ? "skipped" : "NOT skipped (it returns a value)", g_cur.valid ? g_cur.key : 0);
}
// One step of the volume mode, heard at once when the track is the one playing
void mode_step(int dir) {
    if (!dir) return;
    const int before = P.pct;
    P.pct = step(P.pct, dir);
    if (P.pct == before) return;
    P.dirty = true;
    g_file.tracks[P.key].volume = P.pct;               // heard at once: apply() reads the file's table
    if (g_file.tracks[P.key].title.empty()) g_file.tracks[P.key].title = P.title;
    const bool playing = g_cur.valid && g_cur.key == P.key;
    const std::string done = playing ? apply(false) : std::string("not the track playing: heard at its next start");
    logf("music volume: \"%s\" (%u): %d %% -> %d %%: %s", P.title.c_str(), P.key, before, P.pct, done.c_str());
}
void mode_frame(Obj* cm, const Keys& k) {
    const std::string title = msg_of(detail_title(cm));
    if (title != P.title) { leave("another track on the panel", false); return; }
    const char* why = k.y() && !P.prev.y() ? "Y" : k.back && !P.prev.back ? "Back" : k.decide && !P.prev.decide ? "Confirm"
                    : (k.up && !P.prev.up) || (k.down && !P.prev.down) ? "Up / Down (the press moves nothing: the input comes back once released)" : nullptr;
    if (why) { leave(why, false); return; }
    P.held_l = (k.left || k.l2) ? P.held_l + 1 : 0;
    P.held_r = (k.right || k.r2) ? P.held_r + 1 : 0;
    mode_step(pair_dir(P.held_l, P.held_r, k.left || k.l2, k.right || k.r2));
    show_line();
}

// The guide bar's entry "<Y> Volume" (the core's guide_entry, 0.9.65): asked every frame the All tab is shown (or the volume mode
// holds the screen), so the core takes it away as soon as the tab or the screen goes. An older core: no entry (logged once).
void guide_lr();
void guide_frame() {
    if (!menus::shown(menus::MusicVolume)) return;
    const SF6CoreAPI* a = A();
    static bool logged = false;
    if (!a || !C() || !SF6CORE_HAS(a, guide_entry)) {
        if (!logged) { logged = true; logf("music volume: the Native Core has no guide_entry (0.9.65): no Y entry in the guide bar"); }
        return;
    }
    guide_lr();                                          // L2 / R2: every tab
    if (!P.mode && shown_tab() != 0) return;             // Y: the All tab only
    const SF6CoreStatus st = a->guide_entry(C(), 0, kIdYMenus, words::tr(words::W::MusicVolumeGuide));
    if (st != SF6CORE_OK && !logged) { logged = true; logf("music volume: the guide bar entry refused by the core (%d)", (int)st); }
}

void player_frame() {
    // waiting: its Wait state ran in the last frames; or the volume mode holds the screen (its input blocked: whether the game still
    // runs Wait then is not known, the screen shown is enough)
    const bool hook_wait = g_wait_any.load() && g_frame - g_wait_seen.load() <= kWaitGone;
    const bool ours = P.up && (P.mode || P.give_back);
    const bool waiting = (hook_wait && wait_obj()) || ours;
    if (!waiting && !P.up) return;                      // nothing read while the Music Player does not wait for keys
    const SF6CoreAPI* a = A();
    const bool core = a && C() && SF6CORE_HAS(a, ui_agents) && SF6CORE_HAS(a, ui_find_cached) && SF6CORE_HAS(a, ui_find_child);
    Obj* cm = nullptr;
    Obj* agent = waiting && core ? agent_now(&cm) : nullptr;
    if (!agent) {
        if (P.up) {
            P.up = false;
            if (P.mode) leave(!waiting ? "the Music Player is not waiting for keys (closed, or another of its states)" : "the Music Player's screen not shown", true);
            else if (P.give_back || P.blocked) give_back_input("the Music Player is not waiting any more");
        }
        return;
    }
    const Keys k = read_keys();
    if (!P.up) {
        P.up = true;
        P.prev = k;                                         // a key held while the screen came acts only once released
        P.held_l = P.held_r = 0;
        read_bindings("the Music Player's visit");
        Obj* param = param_now();
        if (g_log && !P.diag_done) { log_keys_of_screen(); dump_param(param); }
        merge_tracks(param);
        P.diag_done = P.diag_done || g_log;
        return;
    }
    if (k.decide && !P.prev.decide) P.decide_frame = g_frame;
    if (P.give_back) {
        if (!k.any()) give_back_input("every key up");
    } else if (P.mode) {
        mode_frame(cm, k);
    } else if (k.y() && !P.prev.y() && menus::shown(menus::MusicVolume)) {
        enter(cm, agent, k);
    } else if (((k.l2 && !P.prev.l2) || (k.r2 && !P.prev.r2)) && menus::shown(menus::MusicVolume)) {
        enter(cm, agent, k, true);                          // L2 / R2: the same mode, on every tab, and the first press already steps
        if (P.mode) { P.held_l = k.l2 ? 1 : 0; P.held_r = k.r2 ? 1 : 0; mode_step(pair_dir(P.held_l, P.held_r, k.l2, k.r2)); show_line(); }
    }
    P.prev = k;
    guide_frame();
}

// ---- L2 / R2 on a track: the playlist dialog (app.UIFlowCharaBgmSelect, Character Music and Replay Music's Custom list) ----
// Read in game 08/12: the dialog's param (UIFlowManager's handle of app.UIFlowCharaBgmSelect.UIParam) holds mDispBgmDataList (the
// records of the tracks the tab lists, BgmUiDataUserDataRecord, ManageId) and mBgmList (UIPartsScrollGrid: SelectedIndex, _Grid
// the via.gui.ScrollGrid whose children are the rows, each a SelectItem with its ListIndex, its title the text e_txt_title).
// L2 / R2 (the menus' UIChildTabL / R: nothing in this dialog uses them, its tabs are L1 / R1) lower / raise the focused track by
// 5 (music_volume_logic.hpp), heard at once when it is the track playing. The value is shown on the row: the game's own title
// text preceded by the percent for a track not at 100 (the text is the game's, only its content changes; music_titles.cpp's
// scroller sees it as the row's title). Written back to the file a moment after the last press and when the dialog closes.
TD* t_dlg = nullptr;                         // app.UIFlowCharaBgmSelect.UIParam
Method* m_list_index = nullptr;              // via.gui.SelectItem.get_ListIndex
Method* m_guide_mode = nullptr;              // app.InputGuideManager.GetMode(Int32)
constexpr const char* kRowTitle = "e_txt_title";
constexpr uint32_t kRowsEvery = 2, kSaveAfter = 20;
struct RowTxt { std::string base, written; };
struct Dialog {
    bool up = false;
    Keys prev;
    uint32_t held_l = 0, held_r = 0, dirty_at = 0, rows_at = 0, said = 0;
    bool dirty = false, focus_logged = false;
    std::unordered_map<uintptr_t, RowTxt> rows;
};
Dialog D;

Obj* running_param(TD* t) {
    auto* fm = api().get_managed_singleton("app.UIFlowManager");
    Obj* hs = fm ? get_obj(fm, "_Handles") : nullptr;
    for (int i = 0, n = list_count(hs); i < n; ++i) {
        Obj* h = list_item(hs, i);
        Obj* p = h ? get_obj(h, "<Param>k__BackingField") : nullptr;
        if (!p || p->get_type_definition() != t || !m_fm_active) continue;
        const Ret r = call(m_fm_active, nullptr, { arg_obj(h) });
        if (!r.exception_thrown && (r.dword & 0xFF)) return p;
    }
    return nullptr;
}
int dlg_selected(Obj* dp) {
    Obj* grid = get_obj(dp, "mBgmList");
    if (!alive(grid)) return -1;
    const Ret r = call(grid, "get_SelectedIndex");
    return r.exception_thrown ? -1 : static_cast<int32_t>(r.dword);
}
Obj* dlg_record(Obj* dp, int index) {
    Obj* list = get_obj(dp, "mDispBgmDataList");
    if (!list || index < 0 || index >= count_of(list)) return nullptr;
    return item_of(list, index);
}
// A track's percent moved one step. False: nothing changed (at the end of its range).
bool adjust_track(uint32_t key, const std::string& title, int dir, const char* where) {
    reload_if_changed("L2 / R2");
    const int before = volume_of(g_file, key);
    const int after = step(before, dir);
    if (after == before) return false;
    Track& tr = g_file.tracks[key];
    tr.volume = after;
    if (tr.title.empty()) tr.title = title;
    const bool playing = g_cur.valid && g_cur.key == key;
    const std::string done = playing ? apply(false) : std::string("not the track playing: heard at its next start");
    logf("music volume: %s: \"%s\" (%u): %d %% -> %d %%: %s", where, title.c_str(), key, before, after, done.c_str());
    return true;
}
// The rows' titles: the game's text, then the percent for a track not at 100
void dlg_rows(Obj* dp) {
    Obj* grid = get_obj(dp, "mBgmList");
    Obj* g = alive(grid) ? get_obj(grid, "_Grid") : nullptr;
    if (!g || !m_list_index) return;
    int guard = 0;
    for (Obj* row = call_obj(g, "get_Child"); row && guard < 64; row = call_obj(row, "get_Next"), ++guard) {
        const Ret li = call(m_list_index, row);
        const int idx = li.exception_thrown ? -1 : static_cast<int32_t>(li.dword);
        bool vis_ok = false;
        const bool visible = idx >= 0 && call_bool(row, "get_Visible", {}, &vis_ok) && vis_ok && shown(row);
        Obj* t = visible ? static_cast<Obj*>(A()->ui_find_child(row, kRowTitle, 2)) : nullptr;
        if (!t) continue;
        Obj* rec = dlg_record(dp, idx);
        const uint32_t key = rec ? manage_id(rec) : 0;
        const std::string msg = msg_of(t);
        if (!key || msg.empty()) continue;
        auto it = D.rows.find(reinterpret_cast<uintptr_t>(t));
        const std::string base = (it != D.rows.end() && msg == it->second.written) ? it->second.base : msg;   // else the game wrote it
        const int pct = volume_of(g_file, key);
        const std::string want = pct == kDefault ? base : words::trf(words::W::MusicRowVolume, { std::to_string(pct), base });
        if (msg != want) {
            namescroll::release(t);
            ui::set_text(t, want.c_str());
        }
        if (pct == kDefault) { if (it != D.rows.end()) D.rows.erase(it); }
        else D.rows[reinterpret_cast<uintptr_t>(t)] = RowTxt{ base, want };
    }
}
std::string guide_word() {
    std::string sym;
    if (!m_guide_mode) {
        if (auto* gm = api().get_managed_singleton("app.InputGuideManager"))
            m_guide_mode = method_of(gm->get_type_definition(), "GetMode", 1);
    }
    int mode = kModeKeyboard;
    if (m_guide_mode)
        if (auto* gm = api().get_managed_singleton("app.InputGuideManager")) {
            const Ret r = call(m_guide_mode, gm, { arg_i32(0) });
            if (!r.exception_thrown && (r.dword == kModeGamepad || r.dword == kModeKeyboard)) mode = static_cast<int>(r.dword);
        }
    sym = symbol_of(kIdChildTabR, mode);
    return (sym.empty() ? std::string() : sym + " ") + words::tr(words::W::MusicVolumeGuide);
}
// The guide bar's entry "<L2> <R2> Volume" (core guide_entry, id 1; the Y entry is id 0)
void guide_lr() {
    const SF6CoreAPI* a = A();
    static bool logged = false;
    if (!a || !C() || !SF6CORE_HAS(a, guide_entry)) return;   // said once by guide_frame
    const SF6CoreStatus st = a->guide_entry(C(), 1, kIdChildTabL, guide_word().c_str());
    if (st != SF6CORE_OK && !logged) { logged = true; logf("music volume: the L2 / R2 guide entry refused by the core (%d)", (int)st); }
}
void dlg_save_now(const char* why) {
    if (!D.dirty) return;
    D.dirty = false;
    reload_if_changed("before writing");
    save_file(why);
}
void dlg_close(const char* why) {
    // the rows are the game's and freed with the dialog (it writes every title again when it opens): nothing touched, only forgotten
    dlg_save_now("a track's volume set with L2 / R2");
    logf("music volume: the playlist dialog closed (%s); %zu row title(s) had a percent", why, D.rows.size());
    D = Dialog{};
}
void dialog_frame() {
    if (!t_dlg || !menus::shown(menus::MusicVolume)) return;
    if (!D.up && (g_frame % 6) != 0) return;
    Obj* dp = running_param(t_dlg);
    if (!dp) { if (D.up) dlg_close("the screen is gone"); return; }
    const Keys k = read_keys();
    if (!D.up) {
        D.up = true;
        D.prev = k;                                         // a key held while the dialog came acts only once released
        reload_if_changed("the playlist dialog's visit");
        read_bindings("the playlist dialog's visit");
        logf("music volume: the playlist dialog is up (mDispBgmDataList %d track(s), SelectedIndex %d)", count_of(get_obj(dp, "mDispBgmDataList")), dlg_selected(dp));
        return;
    }
    D.held_l = k.l2 ? D.held_l + 1 : 0;
    D.held_r = k.r2 ? D.held_r + 1 : 0;
    const int dir = pair_dir(D.held_l, D.held_r, k.l2, k.r2);
    bool changed = false;
    if (dir) {
        Obj* rec = dlg_record(dp, dlg_selected(dp));
        const uint32_t key = rec ? manage_id(rec) : 0;
        if (key) {
            if (adjust_track(key, record_title(rec), dir, "the playlist dialog")) { changed = true; D.dirty = true; D.dirty_at = g_frame; }
        } else if (D.said++ < 3) logf("music volume: L2 / R2 refused: the focused track's number not read (SelectedIndex %d)", dlg_selected(dp));
    }
    if (changed || g_frame - D.rows_at >= kRowsEvery) { D.rows_at = g_frame; dlg_rows(dp); }
    if (D.dirty && g_frame - D.dirty_at >= kSaveAfter) dlg_save_now("a track's volume set with L2 / R2");
    D.prev = k;
    guide_lr();
}

// ---- the music starts and stops ------------------------------------------------------------------------------------------
const char* thread_word(DWORD tid) { return !g_game_tid || tid == g_game_tid ? "game thread" : "ANOTHER thread"; }
void on_play(const Ev& e) {
    g_last_event_frame = g_frame;
    if (e.ret == 0) {
        if (g_log) logf("music volume: playBGM instance %d (%u, %u): the game refused it (false): nothing changed", e.inst, e.a, e.b);
        return;
    }
    reload_if_changed("a music start");
    Obj* mgr = reinterpret_cast<Obj*>(e.mgr);
    if (!alive(mgr)) mgr = api().get_managed_singleton("app.sound.SoundBGMManager");
    uint32_t key = 0;
    if (m_key && alive(mgr)) {
        const Ret r = call(m_key, mgr, { arg_i32(e.inst) });
        if (!r.exception_thrown) key = r.dword;
    }
    g_cur = Current{ true, e.inst, key };
    std::string done = key ? apply(false) : std::string("the track not read (getKeyAll gave nothing): ") + apply(false);
    // the Music Player: a track the game starts just after a confirm is the focused row's
    std::string learnt;
    if (key && P.up && !P.mode && g_frame - P.decide_frame <= kDecideWindow) {
        Obj* cm = nullptr;
        if (agent_now(&cm)) {
            const std::string t = msg_of(detail_title(cm));
            if (!t.empty()) { g_learnt[t] = key; learnt = " (the Music Player's row \"" + t + "\")"; }
        }
    }
    if (g_log) {
        const auto tr = g_file.tracks.find(key);
        logf("music volume: playBGM instance %d (%u, %u) on the %s: track %u \"%s\"%s: %s", e.inst, e.a, e.b, thread_word(e.tid), key,
             tr != g_file.tracks.end() ? tr->second.title.c_str() : "", learnt.c_str(), done.c_str());
    }
}
void on_stop(const Ev& e) {
    g_last_event_frame = g_frame;
    if (g_cur.valid && e.inst == g_cur.inst) {
        const uint32_t key = g_cur.key;
        g_cur = Current{};
        const std::string done = apply(false);
        if (g_log) logf("music volume: stopBGM instance %d (%u, %u) on the %s: the current track %u stopped: %s", e.inst, e.a, e.b, thread_word(e.tid), key, done.c_str());
    } else if (g_log) {
        logf("music volume: stopBGM instance %d (%u, %u) on the %s: not the current track (%d): nothing changed", e.inst, e.a, e.b, thread_word(e.tid),
             g_cur.valid ? g_cur.inst : -1);
    }
}
void on_option(const Ev& e) {
    g_ours = false;                                           // the event set VOL_BGM back to the player's own value
    const std::string done = apply(false);
    if (g_log) {
        float base = 0;
        const bool have = read_base(base);
        logf("music volume: %s on the %s (option %d, the player's value %s%.1f): %s", e.type == EvOptUpdated ? "Option.UpdatedOptionValueEvent" : "Option.SavedOptionValueEvent",
             thread_word(e.tid), option_value(), have ? "" : "unread ", base, done.c_str());
    }
}
void drain() {
    if (!g_qn.load()) return;
    std::vector<Ev> q;
    {
        std::lock_guard lk(g_qmx);
        q.swap(g_q);
        g_qn.store(0);
    }
    if (const uint32_t d = g_qdropped.exchange(0)) logf("music volume: %u music event(s) DROPPED (more than 256 in one frame)", d);
    bool option_done = false;
    for (const Ev& e : q) {
        switch (e.type) {
        case EvPlay: on_play(e); break;
        case EvStop: on_stop(e); break;
        case EvOptUpdated:
        case EvOptSaved:
            if (!option_done) { option_done = true; on_option(e); }   // a slider moved: one re-apply per frame
            break;
        case EvPlay2: if (g_log) logf("music volume: diag: playBGM(Int32, Boolean) instance %d (%u) on the %s", e.inst, e.b, thread_word(e.tid)); break;
        case EvTrigger: if (g_log) logf("music volume: diag: SoundBGMManager.trigger(%d) on the %s", e.inst, thread_word(e.tid)); break;
        }
    }
}
// Test build: SoundPlayerManager's playing track, said when it changes with no playBGM / stopBGM seen since the last look (the
// menus' music switched by Wwise states, the open question)
void diag_poll() {
    if (!g_log || !t_spm || (g_frame % kDiagEvery) != 0) return;
    static uint32_t last_p = 0, last_d = 0, last_b = 0, last_look = 0;
    static bool first = true;
    Obj* spm = api().get_managed_singleton(t_spm->get_full_name().c_str());
    if (!alive(spm)) return;
    auto u32 = [&](API::Field* f) { uint32_t v = 0; if (f) if (void* p = f->get_data_raw(spm, false)) std::memcpy(&v, p, 4); return v; };
    const uint32_t p = u32(f_playing), d = u32(f_device), b = u32(f_battle);
    if (!first && (p != last_p || d != last_d || b != last_b)) {
        const bool event = g_last_event_frame > last_look;
        logf("music volume: diag: SoundPlayerManager playing %u -> %u, device %u -> %u, battle instance %d -> %d%s", last_p, p, last_d, d,
             static_cast<int32_t>(last_b), static_cast<int32_t>(b), event ? "" : ": NO playBGM / stopBGM since the last look (the music changed another way)");
    }
    first = false;
    last_p = p; last_d = d; last_b = b; last_look = g_frame;
}

// ---- the hooks' install ----------------------------------------------------------------------------------------------------
void find_sound() {
    auto* tdb = api().tdb();
    t_bgm = tdb->find_type("app.sound.SoundBGMManager");
    t_sound = tdb->find_type("app.sound.SoundManager");
    m_key = t_bgm ? method_of(t_bgm, "getKeyAll(System.Int32)", 1) : nullptr;
    if (m_key && m_key->is_static()) m_key = nullptr;          // the static getKeyAll(KeyCategory, a, b) is another
    m_set = t_sound ? method_of(t_sound, "setGlobalRtpc", 2) : nullptr;
    g_set_static = m_set ? m_set->is_static() : true;
    if (m_set) {
        const auto ps = m_set->get_params();
        TD* et = !ps.empty() ? reinterpret_cast<TD*>(ps[0].t) : nullptr;
        API::Field* vf = et ? et->find_field("VOL_BGM") : nullptr;
        if (vf) g_vol_bgm = vf->get_data<int32_t>(nullptr);
        logf("music volume: %s %s.setGlobalRtpc(%s, ...); VOL_BGM = %d%s", g_set_static ? "static" : "instance", tname(t_sound).c_str(), tname(et).c_str(),
             g_vol_bgm, vf ? "" : " (NOT found by name: 0, PC1's read)");
    }
    for (const char* n : { "VolumeBgmGameParameter", "<VolumeBgmGameParameter>k__BackingField", "_VolumeBgmGameParameter" })
        if (!f_base && t_sound) f_base = field_of(t_sound, n);
    if (f_base) {
        const std::string ft = tname(f_base->get_type());
        g_base_float = ft != "System.Int32";
        logf("music volume: the player's music value: %s.%s (%s, +0x%X; PC1: +0x54)", tname(t_sound).c_str(), f_base->get_name(), ft.c_str(), f_base->get_offset_from_base());
    }
    if (TD* opt = tdb->find_type("app.Option")) m_opt_get = method_of(opt, "GetOptionValue", 1);
    for (const char* n : { "app.sound.SoundPlayerManager", "app.SoundPlayerManager" })
        if (!t_spm) t_spm = tdb->find_type(n);
    if (t_spm) {
        auto fld = [&](const char* a, const char* b) { API::Field* f = field_of(t_spm, a); return f ? f : field_of(t_spm, b); };
        f_playing = fld("<mPlayingBgmId>k__BackingField", "mPlayingBgmId");
        f_device = fld("<mDevicePlayingBgmId>k__BackingField", "mDevicePlayingBgmId");
        f_battle = fld("<mBattleBgmInstanceId>k__BackingField", "mBattleBgmInstanceId");
    }
    t_wait = tdb->find_type("app.UIFlowMusicPlayer.Wait");
    t_param = tdb->find_type("app.UIFlowMusicPlayer.Param");
    t_dlg = tdb->find_type("app.UIFlowCharaBgmSelect.UIParam");
    if (TD* si = tdb->find_type("via.gui.SelectItem")) m_list_index = method_of(si, "get_ListIndex", 0);
    t_digital = tdb->find_type("app.InputAssign.Digital.Id");
    if (TD* fm = tdb->find_type("app.UIFlowManager")) m_fm_active = method_of(fm, "Active", 1);
    if (!m_key || !m_set || !f_base)
        logf("music volume: OFF: %s%s%s not found (game update?)", m_key ? "" : "SoundBGMManager.getKeyAll(Int32) ", m_set ? "" : "SoundManager.setGlobalRtpc ",
             f_base ? "" : "SoundManager.VolumeBgmGameParameter");
}
void start_check() {
    find_sound();
    auto* tdb = api().tdb();
    TD* opt = tdb->find_type("app.Option");
    g_check.add(t_bgm ? method_of(t_bgm, "playBGM(System.Int32, System.UInt32, System.Boolean)", 3) : nullptr, "SoundBGMManager.playBGM(Int32, UInt32, Boolean)");
    g_check.add(t_bgm ? method_of(t_bgm, "stopBGM(System.Int32, System.UInt32, System.UInt32)", 3) : nullptr, "SoundBGMManager.stopBGM(Int32, UInt32, UInt32)");
    g_check.add(opt ? method_of(opt, "UpdatedOptionValueEvent") : nullptr, "Option.UpdatedOptionValueEvent");
    g_check.add(opt ? method_of(opt, "SavedOptionValueEvent") : nullptr, "Option.SavedOptionValueEvent");
    g_check.add(t_wait ? method_of(t_wait, "OnUpdate") : nullptr, "UIFlowMusicPlayer.Wait.OnUpdate");
    g_check.add(t_bgm ? method_of(t_bgm, "playBGM(System.Int32, System.Boolean)", 2) : nullptr, "SoundBGMManager.playBGM(Int32, Boolean) (diag)");
    g_check.add(t_bgm ? method_of(t_bgm, "trigger", 1) : nullptr, "SoundBGMManager.trigger (diag)");
    g_check.start(kCodecheckCache, "music volume");
    g_check_started = true;
}
void install_hooks() {
    g_hooks_done = true;
    g_check.log_summary();
    if (g_check.failed()) { logf("music volume: OFF (the code check failed: no hook)"); return; }
    if (!m_key || !m_set || !f_base) return;
    load_file("start");
    struct H { Hook id; REFPreHookFn pre; REFPostHookFn post; bool diag; };
    const H hooks[] = {
        { kPlay, pre_play, post_play, false }, { kStop, pre_stop, hook_post_pass, false }, { kOptUpdated, hook_pass, post_opt_updated, false },
        { kOptSaved, hook_pass, post_opt_saved, false }, { kWait, pre_wait, hook_post_pass, false }, { kPlay2, pre_play2, hook_post_pass, true },
        { kTrigger, pre_trigger, hook_post_pass, true },
    };
    bool hooked[kHooks] = {};
    for (const H& h : hooks) {
        const auto& e = g_check.entry(h.id);
        Method* m = g_check.method(h.id);
        if (!m) { logf("hook %s: not found (game update?)", e.label.c_str()); continue; }
        if (h.diag && !g_log) continue;
        if (!g_check.unique(h.id)) {
            logf("hook %s: REFUSED (R18): %d other method(s) enter its code, e.g. %s", e.label.c_str(), e.shared, g_check.other_label(h.id).c_str());
            continue;
        }
        if (h.id == kPlay) g_play_static = m->is_static();
        if (h.id == kPlay2) g_play2_static = m->is_static();
        if (h.id == kStop) g_stop_static = m->is_static();
        if (h.id == kTrigger) g_trigger_static = m->is_static();
        if (h.id == kWait) {
            TD* rt = m->get_return_type();
            g_skip_ok.store(m->is_static() == false && (!rt || tname(rt) == "System.Void"));
            logf("music volume: Wait.OnUpdate returns %s (%u parameter(s)): %s while the volume mode has the keys", tname(rt).c_str(), m->get_num_params(),
                 g_skip_ok.load() ? "skipped" : "NOT skipped (only the agent's input blocked)");
        }
        hooked[h.id] = m->add_hook(h.pre, h.post, false) != 0;
        logf("hook %s: %s", e.label.c_str(), hooked[h.id] ? "hooked" : "not hooked");
    }
    g_ready = hooked[kPlay];
    if (!g_ready) { logf("music volume: OFF: playBGM not hooked"); return; }
    if (!hooked[kStop]) logf("music volume: stopBGM not hooked: a stopped track's volume stays until the next start");
    if (!hooked[kOptUpdated] || !hooked[kOptSaved]) logf("music volume: an option event not hooked: a volume change in Options puts the player's value back until the next start");
    if (!hooked[kWait]) logf("music volume: the Music Player's Wait not hooked: no Y (the file still applies)");
    float base = 0;
    const bool have = read_base(base);
    logf("music volume: on (test build 06/12): Music Volume option %d, the player's value %s%.1f; Y in the Music Player %s", option_value(), have ? "" : "unread ", base,
         menus::shown(menus::MusicVolume) ? "on" : "left out (settings.json)");
}

}  // namespace

bool menus_y_held() {
    if (kb_y.scans.empty() && kb_y.vks.empty()) read_bindings("the Fighting Ground list's Training shortcut");
    return read_keys().y();
}
int row_serial() { return g_row_serial; }
bool on_value(int64_t entry, int64_t value) {
    if (g_row_entry < 0 || entry != g_row_entry) return false;
    g_row_in.store(clamp_training(static_cast<double>(value)));     // numbers only here: the next frame writes and applies it
    return true;
}

void frame() {
    try {
        if (!g_hooks_done) {
            if (!g_check_started) start_check();
            if (g_check.done()) install_hooks();
            return;
        }
        if (!g_ready) return;
        g_game_tid = GetCurrentThreadId();
        training_frame();                                  // before the music events: a start this frame plays at the right level
        row_value_frame();
        row_frame();
        dialog_frame();
        player_frame();                                    // first: a confirm pressed this frame is known to the music start it made
        drain();
        diag_poll();
    } catch (...) {
        static uint32_t n = 0;
        if (n++ < 5) logf("music volume: EXCEPTION in a frame (%u)", n);
    }
}

}  // namespace slots::musicvol
