// SF6 Slots -- Drive Impact Sonar (Wael 21/12/2026). The rules, the schedule and the ping's sound: di_sonar_logic.hpp.
//
// The pings are ADDED to the game's own sound: no game call is hooked, skipped or changed (a first build muted "UniqueID 287" through
// app.sound.SoundBattleManager.TriggerSE; that argument is a running request count, not a sound id: it silenced an unrelated request
// and never the DI's startup sound. Removed 21/12.) Two parts, two threads:
//   - The schedule (game thread, every LateUpdateBehavior while the row is above 0): the battle's two fighters read raw at the type
//     database's offsets (gBattle.Player -> sPlayer.mcPlayer -> cPlayer.mpActParam -> ActionParam.Body: AP_Action ActionID,
//     ActionFrame (via.sfix), cPlayer.pl_type), one Track per side; a ping due is pushed into the lock-free queue with its gain (the
//     row's level / 5 x Options' Sound Effects x Master, app.Option.GetOptionValue, read every 30 frames).
//   - The sound (the main output's render thread, master_gain.cpp's ReleaseBuffer): the queue taken, the pings synthesised and added.
// Pings are pushed only while both can work (g_live): the row above 0, the battle's fields read, the main output alive (it wrote within
// 500 ms). Anything missing: no pings, said once in the log.
//
// The row: Options > Audio > Basic Sound Settings, right under Training Music Volume (made again after it each time that one is made:
// musicvol::row_serial), a value 0..10 the kind of row Training Music Volume is (SF6CORE_OPT_SLIDER): 0 = Off (default; nothing read,
// nothing played), 1 = +6 dB over the first On / Off row's level, each step +2 dB, 10 = +24 dB (soft-limited). Stored in
// reframework/data/SF6_CostumeSlots_data/di_sonar.json ("level"; an older file's "on": true reads as 1, false as 0).
#include "slots.hpp"
#include "slots_ui.hpp"
#include "di_sonar.hpp"
#include "di_sonar_logic.hpp"
#include "master_gain.hpp"
#include "music_volume.hpp"
#include "throw_kd.hpp"
#include "words.hpp"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace slots::disonar {
namespace {

constexpr const char* kFile = "reframework/data/SF6_CostumeSlots_data/di_sonar.json";

template <class V> V rd(uintptr_t a) { V v; std::memcpy(&v, reinterpret_cast<const void*>(a), sizeof v); return v; }
std::string tname(TD* td) { return td ? td->get_full_name() : std::string("?"); }
std::string strf(const char* f, ...) {
    char buf[1024];
    va_list a;
    va_start(a, f);
    const int n = vsnprintf(buf, sizeof buf, f, a);
    va_end(a);
    return std::string(buf, n > 0 ? std::min<size_t>(static_cast<size_t>(n), sizeof buf - 1) : 0);
}

// ---- shared with the render thread ----
std::atomic<bool> g_on{ false };           // the row (the file) is above 0
std::atomic<int> g_level{ kLevelDefault };  // the row's value 0..10 (the file's "level")
std::atomic<bool> g_live{ false };         // pings pushed now (the row above 0, the fields read, the main output alive)
std::atomic<bool> g_render_on{ false };    // the render threads pick the main output and mix
std::atomic<bool> g_render_reset{ false }; // the voices dropped at the next mix (the row went Off)
std::atomic<uint32_t> g_stamp{ 0 };        // our frame counter, as the render thread sees it (a ping too old is dropped)
std::atomic<int> g_voices{ 0 };            // voices ringing (render thread)
std::atomic<uint32_t> g_mixed{ 0 }, g_stale{ 0 };   // pings started by the render thread; dropped there as too old
PingQueue g_queue;
Synth g_synth;                             // the render thread's, under g_mixing
std::atomic<bool> g_mixing{ false };

bool g_found = false;                        // setup ran
std::string g_off;                           // why the feature cannot work this session ("" none)
void off(const std::string& why) {
    if (!g_off.empty()) return;
    g_off = why;
    logf("di sonar: OFF this session: %s (no pings)", why.c_str());
}

// ---- the battle's fields ----
struct Hop {                                 // a field reached from an object: inside it (a struct) or through a reference
    uint32_t off = 0;
    bool inl = false;
    uintptr_t from(uintptr_t obj) const { return !obj ? 0 : inl ? obj + off : rd<uintptr_t>(obj + off); }
};
struct Types {
    bool ok = false;
    API::Field* gb_player = nullptr;
    uintptr_t slot_player = 0;
    uint32_t o_mc = 0, o_ap = 0, o_pltype = 0, o_id = 0, o_frame = 0;
    int pltype_size = 0;
    Hop body;
    TD* cplayer = nullptr;
    Method* arr_len = nullptr;
    Method* arr_get = nullptr;
    uintptr_t mc_checked = 0;                // the players' array whose raw layout was checked
} T;
constexpr uintptr_t kArrCount = 0x1C, kArrData = 0x20;   // a managed array: its length, its first element (throw_kd.cpp, cc_game.hpp)

void find_types() {
    auto* tdb = api().tdb();
    TD* gb = tdb->find_type("gBattle");
    TD* sp = tdb->find_type("nBattle.sPlayer");
    TD* ap = tdb->find_type("app.esports.ActionParam");
    TD* act = tdb->find_type("app.esports.AP_Action");
    TD* arr = tdb->find_type("System.Array");
    T.cplayer = tdb->find_type("nBattle.cPlayer");
    std::string why;
    auto fail = [&](const std::string& w) { if (why.empty()) why = w; };
    if (!gb || !sp || !ap || !act || !arr || !T.cplayer) {
        off(strf("a type is missing (gBattle %d, nBattle.sPlayer %d, nBattle.cPlayer %d, app.esports.ActionParam %d, app.esports.AP_Action %d, System.Array %d)",
                 gb != nullptr, sp != nullptr, T.cplayer != nullptr, ap != nullptr, act != nullptr, arr != nullptr));
        return;
    }
    T.gb_player = gb->find_field("Player");
    if (!T.gb_player || !T.gb_player->is_static()) fail("gBattle.Player is not a static");
    API::Field* f_mc = field_of(sp, "mcPlayer");
    API::Field* f_ap = field_of(T.cplayer, "mpActParam");
    API::Field* f_pl = field_of(T.cplayer, "pl_type");
    API::Field* f_body = field_of(ap, "Body");
    API::Field* f_id = field_of(act, "ActionID");
    API::Field* f_fr = field_of(act, "ActionFrame");
    if (!f_mc || !f_ap || !f_pl || !f_body || !f_id || !f_fr)
        fail(strf("a field is missing (sPlayer.mcPlayer %d, cPlayer.mpActParam %d, cPlayer.pl_type %d, ActionParam.Body %d, AP_Action.ActionID %d, .ActionFrame %d)",
                  f_mc != nullptr, f_ap != nullptr, f_pl != nullptr, f_body != nullptr, f_id != nullptr, f_fr != nullptr));
    if (why.empty()) {
        if (f_ap->get_type() != ap) fail("cPlayer.mpActParam is a " + tname(f_ap->get_type()) + ", read an ActionParam");
        if (f_body->get_type() != act) fail("ActionParam.Body is a " + tname(f_body->get_type()) + ", read an AP_Action");
        if (tname(f_id->get_type()) != "System.Int32") fail("AP_Action.ActionID is a " + tname(f_id->get_type()) + ", read an Int32");
        TD* ft = f_fr->get_type();
        if (!ft || !ft->is_valuetype() || ft->get_valuetype_size() != 4) fail("AP_Action.ActionFrame is a " + tname(ft) + ", read a 4-byte sfix");
        T.pltype_size = throwkd::int_size_of(f_pl->get_type());
        if (!T.pltype_size) fail("cPlayer.pl_type is a " + tname(f_pl->get_type()) + ", not an integer");
    }
    T.arr_len = method_of(arr, "get_Length", 0);
    T.arr_get = method_of(arr, "GetValue(System.Int32)", 1);
    if (!T.arr_len || !T.arr_get) fail("System.Array.get_Length / GetValue missing");
    if (!why.empty()) { off(why); return; }
    T.o_mc = f_mc->get_offset_from_base();
    T.o_ap = f_ap->get_offset_from_base();
    T.o_pltype = f_pl->get_offset_from_base();
    T.body.off = f_body->get_offset_from_base();
    T.body.inl = act->is_valuetype();
    T.o_id = T.body.inl ? f_id->get_offset_from_fieldptr() : f_id->get_offset_from_base();
    T.o_frame = T.body.inl ? f_fr->get_offset_from_fieldptr() : f_fr->get_offset_from_base();
    T.ok = true;
    logf("di sonar: the battle's fields: sPlayer.mcPlayer +0x%X, cPlayer.mpActParam +0x%X, cPlayer.pl_type +0x%X (%d bytes), ActionParam.Body %s +0x%X: "
         "AP_Action.ActionID +0x%X, ActionFrame +0x%X (%s)", T.o_mc, T.o_ap, T.o_pltype, T.pltype_size, T.body.inl ? "inside" : "a reference", T.body.off,
         T.o_id, T.o_frame, tname(f_fr->get_type()).c_str());
}

// The battle's players' array (raw; its layout checked against System.Array's own answers once per array, game thread)
uintptr_t players_array() {
    if (!T.slot_player) T.slot_player = reinterpret_cast<uintptr_t>(T.gb_player->get_data_raw(nullptr, false));
    const uintptr_t sp = T.slot_player ? rd<uintptr_t>(T.slot_player) : 0;
    const uintptr_t mc = sp ? rd<uintptr_t>(sp + T.o_mc) : 0;
    if (!mc) return 0;
    if (mc != T.mc_checked) {
        Obj* a = reinterpret_cast<Obj*>(mc);
        if (!alive(a)) return 0;
        const Ret rl = call(T.arr_len, a);
        const int32_t n = rl.exception_thrown ? -1 : static_cast<int32_t>(rl.dword);
        bool same = n >= 2 && n == rd<int32_t>(mc + kArrCount);
        for (int32_t i = 0; same && i < n && i < 8; ++i) {
            const Ret r = call(T.arr_get, a, { arg_i32(i) });
            const uintptr_t e = rd<uintptr_t>(mc + kArrData + 8 * static_cast<uintptr_t>(i));
            same = !r.exception_thrown && reinterpret_cast<uintptr_t>(r.ptr) == e;
            if (same && e) {
                TD* td = reinterpret_cast<Obj*>(e)->get_type_definition();
                same = td && (td == T.cplayer || td->is_derived_from(T.cplayer));
            }
        }
        if (!same) {
            static bool said = false;
            if (!said) { said = true; logf("di sonar: gBattle.Player.mcPlayer is not an array of nBattle.cPlayer laid out as read (count %d): no battle read", n); }
            return 0;
        }
        T.mc_checked = mc;
    }
    return mc;
}
struct Pl { uintptr_t pl = 0; int fighter = -1, action = -1, frame = -1; int32_t raw = 0; };
bool read_side(uintptr_t mc, int i, Pl& p) {
    p.pl = rd<uintptr_t>(mc + kArrData + 8 * static_cast<uintptr_t>(i));
    if (!p.pl) return false;
    const uintptr_t body = T.body.from(rd<uintptr_t>(p.pl + T.o_ap));
    if (!body) return false;
    p.action = rd<int32_t>(body + T.o_id);
    p.raw = rd<int32_t>(body + T.o_frame);
    p.frame = frame_of_sfix(p.raw);
    const uintptr_t pt = p.pl + T.o_pltype;
    p.fighter = T.pltype_size == 1 ? rd<uint8_t>(pt) : T.pltype_size == 2 ? rd<int16_t>(pt) : rd<int32_t>(pt);
    return true;
}
std::string fighter_en(int fid) {
    for (const auto& f : words::kFighterWords) if (f.fid == fid) return f.english;
    return "fighter " + std::to_string(fid);
}

// ---- the volume: Options' Sound Effects x Master ----
Method* m_opt_get = nullptr;
int32_t g_tid_se = 552, g_tid_master = 550;  // app.Option.ValueType SoundSEVolume / SoundMasterVolume (looked up by name, these as read by Profile Mod)
int g_se = -1, g_master = -1;
float g_gain = 1.0f;
void find_volume() {
    auto* tdb = api().tdb();
    if (TD* opt = tdb->find_type("app.Option")) m_opt_get = method_of(opt, "GetOptionValue", 1);
    TD* vt = tdb->find_type("app.Option.ValueType");
    auto value_of = [&](const char* name, int32_t& out) {
        API::Field* f = vt ? vt->find_field(name) : nullptr;
        void* d = f ? f->get_data_raw(nullptr, true) : nullptr;
        if (!d) return false;
        std::memcpy(&out, d, 4);
        return true;
    };
    const bool se = value_of("SoundSEVolume", g_tid_se), ma = value_of("SoundMasterVolume", g_tid_master);
    logf("di sonar: volume: Sound Effects = app.Option.ValueType.SoundSEVolume %d%s, Master = SoundMasterVolume %d%s; app.Option.GetOptionValue %s", g_tid_se,
         se ? "" : " (NOT in the enum: the value Profile Mod reads)", g_tid_master, ma ? "" : " (NOT in the enum: the value Profile Mod reads)",
         m_opt_get ? "found" : "NOT found (both taken at 10)");
}
int opt_value(int32_t tid) {
    if (!m_opt_get) return -1;
    const Ret r = call(m_opt_get, nullptr, { arg_i32(tid) });
    const int v = r.exception_thrown ? -1 : static_cast<int32_t>(r.dword);
    return v >= 0 && v <= kVolMax ? v : -1;
}
void volume_frame(bool force) {
    if (!force && g_frame % 30 != 3) return;
    const int se = opt_value(g_tid_se), ma = opt_value(g_tid_master);
    if (se == g_se && ma == g_master) return;
    g_se = se; g_master = ma;
    g_gain = volume_gain(se < 0 ? kVolMax : se, ma < 0 ? kVolMax : ma);
    logf("di sonar: volume: Sound Effects %d, Master %d: pings at x%.2f (%.1f dB) of their base (one ping's peak %.1f dBFS)", se, ma, g_gain,
         g_gain > 0 ? 20.0 * std::log10(g_gain) : -999.0, g_gain > 0 ? 20.0 * std::log10(g_gain * kBaseAmp * (1.0 + kPartialAmp)) : -999.0);
}

// ---- the file ----
bool g_file_read = false, g_file_broken = false;
void load_file() {
    g_file_read = true;
    const std::string text = read_file(kFile, 4096);
    bool ok = true, legacy = false;
    const int level = parse_level(text, ok, &legacy);
    g_file_broken = !ok;
    g_level.store(level);
    g_on.store(level > 0);
    logf("di sonar: %s %s: level %d (%s)%s", kFile, text.empty() ? "not there" : ok ? "read" : "UNREADABLE (kept as it is)", level, level > 0 ? "On" : "Off",
         legacy ? " -- an older file's \"on\" (true = 5, false = 0), written in the new form at the row's next change" : "");
}
void save_file(int level) {
    if (g_file_broken) { logf("di sonar: %s unreadable: not written over (the value holds until the game closes)", kFile); return; }
    if (!write_file(kFile, write_level(level))) logf("di sonar: %s could not be written", kFile);
}

// ---- the sides ----
struct Side {
    uintptr_t pl = 0;
    int fighter = -1, action = -1, frame = -1;
    Track track;
    int n_di = 0;
};
Side g_side[2];
int g_dis = 0;                               // Drive Impacts seen this session (the log's cap)
bool log_di(int n) { return n <= 30 || n % 25 == 0; }
uint32_t g_pushed = 0, g_refused = 0;
bool g_first_read_logged = false;

void reset_sides() {
    for (Side& s : g_side) s = Side{};
}

void sides_frame() {
    const uintptr_t mc = T.ok ? players_array() : 0;
    for (int i = 0; i < 2; ++i) {
        Side& S = g_side[i];
        Pl p;
        if (!mc || rd<int32_t>(mc + kArrCount) < 2 || !read_side(mc, i, p)) {
            if (S.pl) S = Side{};
            continue;
        }
        if (p.pl != S.pl) {                          // a new fighter (a new battle): checked once, its track new
            if (!alive(reinterpret_cast<Obj*>(p.pl))) continue;
            S = Side{};
            S.pl = p.pl;
            S.fighter = p.fighter;
            if (!g_first_read_logged) {
                g_first_read_logged = true;
                logf("di sonar: first battle read: P%d %s (fighter %d), action %d, ActionFrame raw 0x%08X = frame %d", i + 1, fighter_en(p.fighter).c_str(), p.fighter,
                     p.action, static_cast<uint32_t>(p.raw), p.frame);
            }
        }
        S.action = p.action;
        S.frame = p.frame;
        const Step st = track(S.track, is_di(S.fighter, p.action), p.action, p.frame, g_frame);
        if (st.entered) {
            ++g_dis;
            ++S.n_di;
            if (log_di(g_dis))
                logf("di sonar: P%d %s (fighter %d) Drive Impact #%d: action %d entered, first seen at frame %d (ActionFrame raw 0x%08X)", i + 1,
                     fighter_en(S.fighter).c_str(), S.fighter, g_dis, p.action, p.frame, static_cast<uint32_t>(p.raw));
        }
        if (st.resumed && log_di(g_dis)) logf("di sonar: P%d's Drive Impact back at frame %d (left %u frame(s) ago: a rollback): the same DI, its pings kept", i + 1, p.frame, g_frame - S.track.left_at);
        if (st.ping >= 0) {
            PingEvent e;
            e.index = st.ping;
            e.gain = g_gain * level_gain(g_level.load(std::memory_order_relaxed));   // SE x Master x the row's level (level_gain)
            e.stamp = g_frame & kStampMask;
            if (g_live.load(std::memory_order_relaxed) && g_queue.push(e)) ++g_pushed;
            else ++g_refused;
        }
        if (st.left && log_di(g_dis)) {
            std::string fr;
            for (int k = 0; k < kPings; ++k) if (st.done.fired_at[k] >= 0) fr += (fr.empty() ? "" : ", ") + std::to_string(st.done.fired_at[k]);
            logf("di sonar: P%d's Drive Impact left at frame %d: %d/7 pings, at frames %s%s (session: %u pushed, %u not pushed (not live / queue full); "
                 "the render thread started %u, dropped %u too late)", i + 1, st.done.last_frame, st.done.count(), fr.empty() ? "none" : fr.c_str(),
                 st.done.count() < kPings && st.done.last_frame < ping_frame(kPings - 1) ? " (left before 24: the rest dropped)" : "", g_pushed, g_refused,
                 g_mixed.load(std::memory_order_relaxed), g_stale.load(std::memory_order_relaxed));
        }
    }
}

// ---- the row: Options > Audio > Basic Sound Settings, under Training Music Volume ----
const SF6CoreAPI* A() { return ui::core(); }
SF6CoreClient* C() { return ui::client(); }
constexpr int32_t kTabAudio = 4;             // app.Option.TabType.Audio (music_volume.cpp)
constexpr int32_t kSectionBasicSound = 500;  // app.Option.GroupType of Basic Sound Settings
bool g_row_off = false;
int64_t g_row_group = -1, g_row_entry = -1;
int g_row_shown = kLevelDefault;             // the value the row holds (0..10)
int g_row_after = -1;                        // the Training row's serial it was made after
std::string g_row_built;
std::atomic<int> g_row_in{ -1 };             // a value the player gave the row (on_value): 0..10; -1 none

// The row made again (the old one removed first): a value 0..10 as Training Music Volume's (music_volume.cpp row_make)
bool row_make(const std::string& title, const std::string& desc, const char** why) {
    const SF6CoreAPI* a = A();
    if (g_row_group >= 0) a->opt_remove_group(C(), g_row_group);
    g_row_group = g_row_entry = -1;
    g_row_built.clear();
    g_row_group = a->opt_group(C(), "slots.di_sonar", "Slots Loader", "");
    if (g_row_group < 0) { *why = "opt_group refused"; return false; }
    SF6CoreOptEntryDesc d{};
    d.struct_size = sizeof d;
    d.kind = SF6CORE_OPT_SLIDER; d.key = "di_sonar"; d.title = title.c_str(); d.desc = desc.c_str();
    d.min_val = 0; d.max_val = kLevelMax; d.value = g_level.load();
    g_row_entry = a->opt_entry(C(), g_row_group, &d);
    if (g_row_entry < 0) { *why = "opt_entry refused"; return false; }
    if (a->opt_group_place(C(), g_row_group, kTabAudio, kSectionBasicSound) != SF6CORE_OK) { *why = "opt_group_place refused"; return false; }
    a->opt_rebuild(C());
    a->opt_ensure_built(C());
    g_row_shown = static_cast<int>(d.value);
    return true;
}
void row_frame() {
    if (g_row_off || g_frame % 30 != 17) return;
    const SF6CoreAPI* a = A();
    const char* no = !a || !C() ? "no core"
                   : !SF6CORE_HAS(a, opt_group_place) || !SF6CORE_HAS(a, opt_set_value) ? "the core has no opt_set_value (older than 0.9.8)"
                   : !menus::shown(menus::DiSonarRow) ? "left out (settings.json)" : nullptr;
    if (no) {
        g_row_off = true;
        logf("di sonar: no Drive Impact Sonar row (%s); di_sonar.json still applies", no);
        return;
    }
    if (a->opt_window_open()) return;                             // never under the player's hands in the core's window
    const std::string title = words::tr(words::W::SonarRow), desc = words::trf(words::W::SonarDesc, { words::game(words::G::Off) });
    const std::string sig = title + "\x1d" + desc;
    const int serial = musicvol::row_serial();
    if (sig != g_row_built || serial != g_row_after) {
        const bool had = g_row_entry >= 0;
        const char* why = nullptr;
        if (!row_make(title, desc, &why)) {
            if (g_row_group >= 0) a->opt_remove_group(C(), g_row_group);
            g_row_group = g_row_entry = -1;
            g_row_off = true;
            logf("di sonar: no Drive Impact Sonar row (%s)", why);
            return;
        }
        g_row_built = sig;
        g_row_after = serial;
        logf("di sonar: the Drive Impact Sonar row %s in Options > Audio (tab %d, section %d, after the Training Music Volume row made %d time(s)), value %d: \"%s\"",
             had ? "made again" : "placed", kTabAudio, kSectionBasicSound, serial, g_row_shown, title.c_str());
        return;
    }
    const int want = g_level.load();                              // (the file edited by hand)
    if (g_row_entry >= 0 && want != g_row_shown && a->opt_set_value(C(), g_row_entry, want) == SF6CORE_OK) g_row_shown = want;
}

void set_level(int level, const char* why) {
    level = std::clamp(level, 0, kLevelMax);
    if (level == g_level.load()) return;
    const bool on = level > 0;
    g_level.store(level);
    g_on.store(on);
    save_file(level);
    if (!on) {                                   // 0 = Off, as the first row's Off
        g_live.store(false);
        g_render_on.store(false);
        g_render_reset.store(true);
        reset_sides();
    }
    const float lg = level_gain(level);
    logf("di sonar: level %d (%s): %s (%s)%s", level, why, on ? "On" : "Off",
         on ? strf("pings at x%.2f of the first build's On, %+.1f dB", lg, 20.0 * std::log10(lg)).c_str() : "nothing read, nothing played",
         on && !g_off.empty() ? (" -- but OFF this session: " + g_off).c_str() : "");
}

bool g_was_live = false;
int g_live_logs = 0;

}  // namespace

void setup() {
    try {
        if (!g_file_read) load_file();
        find_types();
        find_volume();
        g_found = true;
        logf("di sonar: level %d (%s); no game call hooked: the pings are added to the game's own sound", g_level.load(), g_on.load() ? "On" : "Off");
    } catch (...) {
        off("an exception while its types and methods were read");
    }
}

void frame() {
    try {
        g_stamp.store(g_frame & kStampMask, std::memory_order_relaxed);
        if (!g_file_read) load_file();
        const int in = g_row_in.exchange(-1);
        if (in >= 0) { g_row_shown = in; set_level(in, "the row"); }   // (the row already shows it: nothing sent back to it)
        row_frame();
        const bool on = g_on.load();
        if (!on || !g_off.empty() || !g_found) {
            if (g_was_live) { g_was_live = false; g_live.store(false); }
            if (g_render_on.load(std::memory_order_relaxed)) g_render_on.store(false);
            return;
        }
        const bool ready = T.ok && mastergain::installed();
        g_render_on.store(ready);
        if (!ready) {
            static bool said = false;
            if (!said && !mastergain::installed()) { said = true; off("the sound-card stage is not installed (master_gain.cpp): no output to mix the pings into"); }
            return;
        }
        std::string desc;
        static uint32_t ready_frames = 0;
        static bool picked = false;
        if (mastergain::main_changed(desc)) { picked = true; logf("di sonar: the pings go into %s", desc.c_str()); }
        if (!picked && ++ready_frames == 300)
            logf("di sonar: no output picked for the pings after 5 s (no shared float / PCM client of the game writing: exclusive mode? see the "
                 "\"master gain: render client\" lines): no pings");
        const bool live = mastergain::main_alive();
        g_live.store(live);
        if (live != g_was_live) {
            if (g_live_logs < 10) {
                ++g_live_logs;
                logf("di sonar: %s", live ? "ready: pings on" : "the main output stopped writing (500 ms): no pings until it is back");
            }
            g_was_live = live;
        }
        static bool vol_first = true;
        volume_frame(vol_first);
        vol_first = false;
        sides_frame();
    } catch (...) {
        static uint32_t n = 0;
        if (n++ < 5) logf("di sonar: EXCEPTION in a frame (%u)", n);
    }
}

bool on_value(int64_t entry, int64_t value) {
    if (g_row_entry < 0 || entry != g_row_entry) return false;
    g_row_in.store(clamp_level(static_cast<double>(value)));     // numbers only here: the next frame writes and applies it
    return true;
}

// ---- the render thread ----
bool render_on() { return g_render_on.load(std::memory_order_relaxed); }
bool render_busy() { return !g_queue.empty() || g_voices.load(std::memory_order_relaxed) > 0; }
void render_mix(float* data, size_t frames, uint32_t channels, uint32_t rate) {
    if (g_mixing.exchange(true, std::memory_order_acquire)) return;   // another render thread in it (the main output just changed): this buffer without
    if (g_render_reset.exchange(false) || g_synth.rate() != rate) g_synth.prepare(rate);
    const uint32_t now = g_stamp.load(std::memory_order_relaxed);
    PingEvent e;
    while (g_queue.pop(e)) {
        if (stamp_diff(now, e.stamp) > 12) { g_stale.fetch_add(1, std::memory_order_relaxed); continue; }   // waited 200 ms: too late to mean anything
        g_synth.start(e.index, e.gain);
        g_mixed.fetch_add(1, std::memory_order_relaxed);
    }
    g_synth.render_add(data, frames, channels);
    g_voices.store(g_synth.playing(), std::memory_order_relaxed);
    g_mixing.store(false, std::memory_order_release);
}

}  // namespace slots::disonar
