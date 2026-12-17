// SF6 Slots -- native plugin: the first 2-PC Test Room match's diagnostics, settings.json "two_pc_diag" (off when missing; the
// coordinator turns it on for the test). READ ONLY: no hook, nothing written into the game, no input; the game thread only.
//
// 1. The sync log (reframework/data/SF6_CostumeSlots_data/two_pc_<yyyymmdd>.log), in a live Test Room battle (throw_kd.cpp's
//    step: online, the room's values read). Each PC writes, from its own copy of the battle:
//      BATTLE_START  the room's values in force (N, P, X, raw Drive Rush), the room's bits, both fighters (cPlayer.pl_type, name);
//      S             every 60 battle frames (nBattle.sGame.stage_timer, the game's own counter: a multiple of 60), with the round
//                    (app.BattleRound.RoundNo), sGame.fight_st, and for each fighter pos.x / pos.y (raw 16.16), vital_new,
//                    focus_new (the Drive gauge), mpActParam.Body.ActionID and ActionFrame (raw 16.16), and their hash;
//      STATE         each change of sGame.fight_st (a round's start and end among them), the same values and hash;
//      ROUND         each change of RoundNo; FIGHT_END when sGame.is_fight_end turns true; BATTLE_END with the last values read.
//    Two PCs in sync write the same values at the same (round, frame): C:\t\throwkd\two_pc_diff.py. An online battle runs ahead
//    on predicted inputs and rolls back: a sample read on a predicted frame may differ for one line and agree again later (not a
//    desync); a desync stays.
// 2. The probe (reframework/data/SF6_CostumeSlots_data/two_pc_probe_<yyyymmdd>.log), toward rule 2: once when seated at a booth of
//    a room (CustomRoomManager.GetSitBoothInfo, again when it changes) and once at each Custom Room battle's start, every field as
//    the running game holds it: app.CustomRoomManager (RoomInfo with its members' RoomMemberInfo / CharacterSettingInfoList /
//    FighterProfileInfo.TemporaryBattleSetting, MatchEstablishInfo with BattleBoothInfo.PlayersInfo.BoothPlayerExtFighterProfile
//    InfoList and MatchSettingList), app.MatchingManager.CustomRoomMatchEstablishInfo, the booth sat at; then the field list of
//    every type met, and (the first probe of the session) of every type of the running type database whose name holds one of
//    kKeywords. Each PC dumps both players: its own (what it sent) and the other's (what it received).
#include "slots.hpp"
#include "two_pc.hpp"
#include "two_pc_logic.hpp"
#include "throw_kd.hpp"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>

namespace slots::twopc {
namespace {

constexpr const char* kDir = "reframework/data/SF6_CostumeSlots_data";
constexpr uintptr_t kArrCount = 0x1C;
constexpr int kMaxDepth = 9, kItems = 16, kMaxLines = 25000;
const char* const kKeywords[] = { "TemporaryBattleSetting", "MatchSetting", "ExtFighterProfile", "FighterProfileInfo", "CharacterSettingInfo",
                                  "RoomMemberInfo", "BoothPlayer", "BattleBoothMatch", "CustomRoomCabinet", "BattleBoothPlayers" };

std::atomic<int> g_on{-1};
bool g_broken = false;                     // an exception: off until the game restarts
uint32_t g_frames = 0;

std::string strf(const char* f, ...) {
    char buf[2048];
    va_list a;
    va_start(a, f);
    vsnprintf(buf, sizeof buf, f, a);
    va_end(a);
    return buf;
}
std::string today() {
    SYSTEMTIME t;
    GetLocalTime(&t);
    return strf("%04u%02u%02u", t.wYear, t.wMonth, t.wDay);
}
std::string clock_text() {
    SYSTEMTIME t;
    GetLocalTime(&t);
    return strf("%02u:%02u:%02u.%03u", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
}
std::string path_of(const char* kind) { return std::string(kDir) + "/" + kind + "_" + today() + ".log"; }
bool append(const char* kind, const std::string& text) {
    CreateDirectoryA(kDir, nullptr);
    FILE* f = std::fopen(path_of(kind).c_str(), "ab");
    if (!f) return false;
    const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    std::fclose(f);
    return ok;
}
void sync_line(const std::string& s) { append("two_pc", s + " t=" + clock_text() + "\n"); }
std::string td_name(TD* td) { return td ? td->get_full_name() : std::string("?"); }
int64_t read_sint(const void* p, int size) {
    if (!p) return -1;
    if (size == 1) return *static_cast<const int8_t*>(p);
    if (size == 2) { int16_t v; std::memcpy(&v, p, 2); return v; }
    if (size == 8) { int64_t v; std::memcpy(&v, p, 8); return v; }
    int32_t v; std::memcpy(&v, p, 4); return v;
}
int int_size(TD* td) {
    if (!td) return 0;
    if (td->is_enum()) td = td->get_underlying_type();
    const std::string n = td_name(td);
    if (n == "System.SByte" || n == "System.Byte" || n == "System.Boolean") return 1;
    if (n == "System.Int16" || n == "System.UInt16") return 2;
    if (n == "System.Int32" || n == "System.UInt32") return 4;
    if (n == "System.Int64" || n == "System.UInt64") return 8;
    return 0;
}
// An enum's constant names (its static fields' initial values)
const std::map<int64_t, std::string>& enum_names(TD* e) {
    static std::map<TD*, std::map<int64_t, std::string>> cache;
    auto it = cache.find(e);
    if (it != cache.end()) return it->second;
    std::map<int64_t, std::string>& m = cache[e];
    const int sz = int_size(e);
    for (API::Field* f : e->get_fields())
        if (f && f->is_static() && m.size() < 512)
            if (const void* d = f->get_init_data()) m.emplace(read_sint(d, sz ? sz : 4), f->get_name() ? f->get_name() : "?");
    return m;
}

// ================================================================================================================================
// 1. The sync log
// ================================================================================================================================
struct Types {
    bool tried = false, ok = false;
    std::string why;
    API::Field* gb_game = nullptr, *gb_round = nullptr;
    uintptr_t slot_game = 0, slot_round = 0;
    API::Field* stage = nullptr, *fight = nullptr, *fight_end = nullptr, *round_no = nullptr;
    TD* fight_td = nullptr;
    int fight_size = 0, round_size = 0;
    API::Field* pos = nullptr, *px = nullptr, *py = nullptr, *sv = nullptr;   // cPlayer.pos (via.Sfix3) .x .y (via.sfix) .v
    API::Field* hp = nullptr, *drive = nullptr, *ap = nullptr, *body = nullptr, *aid = nullptr, *af = nullptr, *pltype = nullptr;
    bool body_vt = false;
    int pltype_size = 0;
} T;

bool types() {
    if (T.tried) return T.ok;
    T.tried = true;
    auto* tdb = api().tdb();
    auto fail = [](const std::string& w) { if (T.why.empty()) T.why = w; };
    TD* gb = tdb->find_type("gBattle");
    TD* pl = tdb->find_type("nBattle.cPlayer");
    TD* sfix = tdb->find_type("via.sfix");
    TD* sfix3 = tdb->find_type("via.Sfix3");
    if (!gb || !pl || !sfix || !sfix3) { T.why = "a type is missing (gBattle, nBattle.cPlayer, via.sfix, via.Sfix3)"; return false; }
    auto need = [&](TD* td, const char* name, const char* type_name = nullptr) -> API::Field* {
        API::Field* f = td ? field_of(td, name) : nullptr;
        if (!f) { fail(strf("%s.%s missing", td_name(td).c_str(), name)); return nullptr; }
        if (type_name && td_name(f->get_type()) != type_name) fail(strf("%s.%s is a %s, read a %s", td_name(td).c_str(), name, td_name(f->get_type()).c_str(), type_name));
        return f;
    };
    T.gb_game = need(gb, "Game");
    T.gb_round = need(gb, "Round");
    if (T.gb_game && !T.gb_game->is_static()) fail("gBattle.Game not a static");
    if (T.gb_round && !T.gb_round->is_static()) fail("gBattle.Round not a static");
    TD* game = T.gb_game ? T.gb_game->get_type() : nullptr;
    TD* round = T.gb_round ? T.gb_round->get_type() : nullptr;
    T.stage = need(game, "stage_timer", "System.UInt32");
    T.fight = need(game, "fight_st");
    T.fight_end = need(game, "is_fight_end", "System.Boolean");
    T.round_no = need(round, "RoundNo");
    T.fight_td = T.fight ? T.fight->get_type() : nullptr;
    T.fight_size = int_size(T.fight_td);
    T.round_size = T.round_no ? int_size(T.round_no->get_type()) : 0;
    if (T.fight && !T.fight_size) fail("sGame.fight_st is not an integer / enum");
    if (T.round_no && !T.round_size) fail("BattleRound.RoundNo is not an integer");
    T.pos = need(pl, "pos", "via.Sfix3");
    T.px = need(sfix3, "x", "via.sfix");
    T.py = need(sfix3, "y", "via.sfix");
    T.sv = need(sfix, "v", "System.Int32");
    T.hp = need(pl, "vital_new", "System.Int32");
    T.drive = need(pl, "focus_new", "System.Int32");
    T.ap = need(pl, "mpActParam");
    TD* ap = T.ap ? T.ap->get_type() : nullptr;
    T.body = need(ap, "Body");
    TD* body = T.body ? T.body->get_type() : nullptr;
    T.body_vt = body && body->is_valuetype();
    T.aid = need(body, "ActionID", "System.Int32");
    T.af = need(body, "ActionFrame", "via.sfix");
    T.pltype = need(pl, "pl_type");
    T.pltype_size = T.pltype ? int_size(T.pltype->get_type()) : 0;
    if (ap && ap->is_valuetype()) fail("cPlayer.mpActParam is a struct, read a class");
    T.ok = T.why.empty();
    logf("two pc: the sync log's fields %s%s", T.ok ? "ready" : "NOT read: ", T.ok ? "" : T.why.c_str());
    return T.ok;
}
uintptr_t static_obj(API::Field* f, uintptr_t& slot) {
    if (!slot) slot = reinterpret_cast<uintptr_t>(f->get_data_raw(nullptr, false));
    uintptr_t v = 0;
    if (slot) std::memcpy(&v, reinterpret_cast<const void*>(slot), sizeof v);
    return v;
}
int32_t sfix_raw(const void* sfix) { int32_t v = 0; if (sfix) std::memcpy(&v, T.sv->get_data_raw(const_cast<void*>(sfix), true), 4); return v; }
int32_t i32_at(API::Field* f, void* base, bool vt) { int32_t v = 0; if (base) std::memcpy(&v, f->get_data_raw(base, vt), 4); return v; }

bool read_player(uintptr_t a, Pl& p) {
    void* pl = reinterpret_cast<void*>(a);
    if (!alive(reinterpret_cast<Obj*>(pl))) return false;
    void* pos = T.pos->get_data_raw(pl, false);
    p.x = sfix_raw(T.px->get_data_raw(pos, true));
    p.y = sfix_raw(T.py->get_data_raw(pos, true));
    p.hp = i32_at(T.hp, pl, false);
    p.drive = i32_at(T.drive, pl, false);
    void* ap = *static_cast<void**>(T.ap->get_data_raw(pl, false));
    if (!ap) return true;
    void* body = T.body_vt ? T.body->get_data_raw(ap, false) : *static_cast<void**>(T.body->get_data_raw(ap, false));
    if (!body) return true;
    p.act = i32_at(T.aid, body, T.body_vt);
    p.af = sfix_raw(T.af->get_data_raw(body, T.body_vt));
    return true;
}
bool read_sample(const Battle& b, Sample& s) {
    const uintptr_t game = static_obj(T.gb_game, T.slot_game), round = static_obj(T.gb_round, T.slot_round);
    if (!game || !round) return false;
    void* g = reinterpret_cast<void*>(game);
    std::memcpy(&s.frame, T.stage->get_data_raw(g, false), 4);
    s.fight = static_cast<int32_t>(read_sint(T.fight->get_data_raw(g, false), T.fight_size));
    s.round = static_cast<int32_t>(read_sint(T.round_no->get_data_raw(reinterpret_cast<void*>(round), false), T.round_size));
    return read_player(b.pl[0], s.p[0]) && read_player(b.pl[1], s.p[1]);
}
bool fight_end_now() {
    const uintptr_t game = static_obj(T.gb_game, T.slot_game);
    return game && *static_cast<const uint8_t*>(T.fight_end->get_data_raw(reinterpret_cast<void*>(game), false)) != 0;
}
std::string fight_text(int v) {
    const auto& m = enum_names(T.fight_td);
    const auto it = m.find(v);
    return it != m.end() ? strf("%d(%s)", v, it->second.c_str()) : strf("%d", v);
}
std::string fighter_text(uintptr_t pl) {
    const int64_t id = T.pltype_size ? read_sint(T.pltype->get_data_raw(reinterpret_cast<void*>(pl), false), T.pltype_size) : -1;
    return strf("%lld(%s)", static_cast<long long>(id), throwkd::fighter_name(reinterpret_cast<Obj*>(pl)).c_str());
}

struct Sync {
    bool live = false;
    uintptr_t pl[2] = {};
    int64_t bucket = -1;
    int fight = 0, round = 0;
    bool fight_end = false, have = false;
    Sample last;
    int lines = 0;
} g_sync;

void sync_end(const char* why) {
    if (!g_sync.live) return;
    if (g_sync.have) sync_line(line_of("BATTLE_END", g_sync.last) + strf(" why=%s", why));
    logf("two pc: sync log ended (%s): %d line(s) in %s", why, g_sync.lines + 1, path_of("two_pc").c_str());
    g_sync = Sync{};
}

// ================================================================================================================================
// 2. The probe: every field as the running game holds it
// ================================================================================================================================
struct Dumper {
    std::string out;
    int lines = 0;
    bool cut = false;
    std::unordered_set<uintptr_t> seen;
    std::set<TD*> met;
    Method* arr_get = nullptr;
    TD* arr_td = nullptr, *delegate_td = nullptr;

    void line(int depth, const std::string& s) {
        if (lines >= kMaxLines) { cut = true; return; }
        out.append(static_cast<size_t>(depth) * 2, ' ');
        out += s;
        out += '\n';
        ++lines;
    }
    // a number, a Boolean, an enum (with its name), a string: its text; false for anything else
    bool scalar(TD* t, const void* p, std::string& v) {
        if (!t || !p) return false;
        const std::string n = td_name(t);
        if (t->is_enum()) {
            const int sz = int_size(t);
            const int64_t x = read_sint(p, sz ? sz : 4);
            const auto& m = enum_names(t);
            const auto it = m.find(x);
            v = it != m.end() ? strf("%lld (%s)", static_cast<long long>(x), it->second.c_str()) : strf("%lld", static_cast<long long>(x));
            return true;
        }
        if (n == "System.Boolean") { v = *static_cast<const uint8_t*>(p) ? "true" : "false"; return true; }
        if (n == "System.SByte") { v = strf("%d", *static_cast<const int8_t*>(p)); return true; }
        if (n == "System.Byte") { v = strf("%u", *static_cast<const uint8_t*>(p)); return true; }
        if (n == "System.Int16") { int16_t x; std::memcpy(&x, p, 2); v = strf("%d", x); return true; }
        if (n == "System.UInt16" || n == "System.Char") { uint16_t x; std::memcpy(&x, p, 2); v = strf("%u", x); return true; }
        if (n == "System.Int32") { int32_t x; std::memcpy(&x, p, 4); v = strf("%d", x); return true; }
        if (n == "System.UInt32") { uint32_t x; std::memcpy(&x, p, 4); v = strf("%u (0x%X)", x, x); return true; }
        if (n == "System.Int64") { int64_t x; std::memcpy(&x, p, 8); v = strf("%lld", static_cast<long long>(x)); return true; }
        if (n == "System.UInt64") { uint64_t x; std::memcpy(&x, p, 8); v = strf("%llu (0x%llX)", static_cast<unsigned long long>(x), static_cast<unsigned long long>(x)); return true; }
        if (n == "System.Single") { float x; std::memcpy(&x, p, 4); v = strf("%g", x); return true; }
        if (n == "System.Double") { double x; std::memcpy(&x, p, 8); v = strf("%g", x); return true; }
        return false;
    }
    bool closed(TD* td) {               // types never opened: delegates, the engine's objects, the interface's
        const std::string n = td_name(td);
        if (delegate_td && (td == delegate_td || td->is_derived_from(delegate_td))) return true;
        return n.rfind("via.", 0) == 0 || n.rfind("app.UI", 0) == 0 || n.rfind("System.Threading", 0) == 0 || n.rfind("System.Reflection", 0) == 0 ||
               n.rfind("System.Type", 0) == 0 || n.rfind("System.RuntimeType", 0) == 0;
    }
    void fields(void* base, bool vt, TD* td, int depth) {
        for (TD* t = td; t; t = t->get_parent_type()) {
            const std::string tn = td_name(t);
            if (tn == "System.Object" || tn == "System.ValueType") break;
            for (API::Field* f : t->get_fields()) {
                if (!f || f->is_static()) continue;
                TD* ft = f->get_type();
                const char* name = f->get_name() ? f->get_name() : "?";
                void* p = f->get_data_raw(base, vt);
                std::string v;
                if (!ft || !p) { line(depth, strf("%s : %s = (not read)", name, td_name(ft).c_str())); continue; }
                if (scalar(ft, p, v)) { line(depth, strf("%s : %s = %s", name, td_name(ft).c_str(), v.c_str())); continue; }
                if (ft->is_valuetype()) {
                    met.insert(ft);
                    if (depth >= kMaxDepth) { line(depth, strf("%s : %s (struct, deeper: not opened)", name, td_name(ft).c_str())); continue; }
                    line(depth, strf("%s : %s {", name, td_name(ft).c_str()));
                    fields(p, true, ft, depth + 1);
                    continue;
                }
                object(*static_cast<Obj**>(p), depth, name);
            }
        }
    }
    void object(Obj* o, int depth, const std::string& label) {
        if (!o) { line(depth, label + " = null"); return; }
        if (!alive(o)) { line(depth, label + " = (not a managed object)"); return; }
        TD* td = o->get_type_definition();
        const std::string n = td_name(td);
        if (td) met.insert(td);
        if (n == "System.String") {
            std::string t = str(o);
            if (t.size() > 300) t = t.substr(0, 300) + "...";
            std::replace(t.begin(), t.end(), '\n', ' ');
            std::replace(t.begin(), t.end(), '\r', ' ');
            line(depth, label + " = \"" + t + "\"");
            return;
        }
        const uintptr_t a = reinterpret_cast<uintptr_t>(o);
        std::string v;
        if (td && td->is_valuetype() && scalar(td, reinterpret_cast<const char*>(o) + 0x10, v)) { line(depth, label + " = " + v + " (boxed)"); return; }
        if (seen.count(a)) { line(depth, strf("%s = %s (seen above @%llX)", label.c_str(), n.c_str(), static_cast<unsigned long long>(a))); return; }
        if (!td || closed(td)) { line(depth, label + " = " + n + " (not opened)"); return; }
        if (depth >= kMaxDepth) { line(depth, label + " = " + n + " (deeper: not opened)"); return; }
        seen.insert(a);
        if ((arr_td && td->is_derived_from(arr_td)) || (n.size() > 2 && n.compare(n.size() - 2, 2, "[]") == 0)) {
            int32_t count = 0;
            std::memcpy(&count, reinterpret_cast<const void*>(a + kArrCount), 4);
            line(depth, strf("%s = %s [%d]", label.c_str(), n.c_str(), count));
            for (int32_t i = 0; i < count && i < kItems; ++i) {
                const Ret r = call(arr_get, o, { arg_i32(i) });
                if (r.exception_thrown) { line(depth + 1, strf("[%d] = (not read)", i)); continue; }
                object(reinterpret_cast<Obj*>(r.ptr), depth + 1, strf("[%d]", i));
            }
            if (count > kItems) line(depth + 1, strf("... %d more", count - kItems));
            return;
        }
        line(depth, strf("%s = %s @%llX {", label.c_str(), n.c_str(), static_cast<unsigned long long>(a)));
        fields(o, false, td, depth + 1);
    }
    void type_fields(TD* td) {
        if (!td) return;
        std::string parents;
        for (TD* p = td->get_parent_type(); p; p = p->get_parent_type()) parents += (parents.empty() ? "" : " < ") + td_name(p);
        line(0, strf("TYPE %s (%s, %u bytes)%s%s", td_name(td).c_str(), td->is_valuetype() ? "struct" : td->is_enum() ? "enum" : "class",
                     td->is_valuetype() ? td->get_valuetype_size() : td->get_size(), parents.empty() ? "" : " : ", parents.c_str()));
        for (TD* t = td; t; t = t->get_parent_type()) {
            const std::string tn = td_name(t);
            if (tn == "System.Object" || tn == "System.ValueType") break;
            for (API::Field* f : t->get_fields()) {
                if (!f) continue;
                line(1, strf("%s%s : %s +0x%X%s", t == td ? "" : (tn + ".").c_str(), f->get_name() ? f->get_name() : "?", td_name(f->get_type()).c_str(),
                             f->is_static() ? 0u : td->is_valuetype() ? f->get_offset_from_fieldptr() : f->get_offset_from_base(),
                             f->is_static() ? " static" : ""));
            }
        }
    }
};

bool g_scanned = false;                    // the type database's keyword scan: the first probe of the session only
uintptr_t g_probe_pl[2] = {};              // the last Custom Room battle probed
uint64_t g_seat_key = 0;                   // the last seat probed (the room, the booth sat at)

Obj* singleton(const char* name) { return api().get_managed_singleton(name); }

void probe(const char* why) {
    Dumper d;
    auto* tdb = api().tdb();
    d.arr_td = tdb->find_type("System.Array");
    d.delegate_td = tdb->find_type("System.MulticastDelegate");
    d.arr_get = d.arr_td ? method_of(d.arr_td, "GetValue(System.Int32)", 1) : nullptr;
    if (!d.arr_get) { logf("two pc: probe (%s) not made: System.Array.GetValue missing", why); return; }
    d.line(0, strf("==== PROBE (%s) t=%s ====", why, clock_text().c_str()));
    Obj* crm = singleton("app.CustomRoomManager");
    d.object(crm, 0, "app.CustomRoomManager");
    if (alive(crm)) {
        TD* td = crm->get_type_definition();
        for (const char* m : { "GetSitBoothInfo", "GetJoinBoothInfo" }) {
            Method* me = method_of(td, m, 0);
            if (!me) { d.line(0, strf("CustomRoomManager.%s() : missing", m)); continue; }
            TD* rt = me->get_return_type();
            const Ret r = call(me, crm);
            if (r.exception_thrown) { d.line(0, strf("CustomRoomManager.%s() : an exception", m)); continue; }
            if (rt && rt->is_valuetype() && rt->get_valuetype_size() > r.bytes.size()) {
                d.line(0, strf("CustomRoomManager.%s() : %s (%u bytes: larger than the call's return, not opened)", m, td_name(rt).c_str(), rt->get_valuetype_size()));
            } else if (rt && rt->is_valuetype()) {
                d.line(0, strf("CustomRoomManager.%s() : %s {", m, td_name(rt).c_str()));
                d.fields(const_cast<uint8_t*>(r.bytes.data()), true, rt, 1);
            } else d.object(reinterpret_cast<Obj*>(r.ptr), 0, strf("CustomRoomManager.%s()", m));
        }
    }
    Obj* mm = singleton("app.MatchingManager");
    if (alive(mm)) {
        if (API::Field* f = field_of(mm->get_type_definition(), "CustomRoomMatchEstablishInfo"))
            d.object(*static_cast<Obj**>(f->get_data_raw(mm, false)), 0, "app.MatchingManager.CustomRoomMatchEstablishInfo");
        else d.line(0, "app.MatchingManager.CustomRoomMatchEstablishInfo : missing");
    } else d.line(0, "app.MatchingManager = null");
    // the field lists: every type met, then (once) every type of the running database named like the ones wanted
    d.line(0, "==== TYPES MET ====");
    std::set<TD*> listed;
    const std::set<TD*> met = d.met;
    for (TD* t : met) { d.type_fields(t); listed.insert(t); }
    if (!g_scanned) {
        g_scanned = true;
        d.line(0, "==== TYPES OF THE RUNNING DATABASE NAMED LIKE THE ONES WANTED ====");
        const uint32_t n = tdb->get_num_types();
        int found = 0;
        for (uint32_t i = 0; i < n; ++i) {
            TD* t = tdb->get_type(i);
            if (!t || listed.count(t)) continue;
            const std::string tn = td_name(t);
            if (tn.rfind("app.", 0) != 0) continue;
            if (std::none_of(std::begin(kKeywords), std::end(kKeywords), [&](const char* k) { return tn.find(k) != std::string::npos; })) continue;
            d.type_fields(t);
            listed.insert(t);
            ++found;
        }
        d.line(0, strf("(%d type(s) of %u)", found, n));
    }
    if (d.cut) d.out += strf("(cut at %d lines)\n", kMaxLines);
    const bool ok = append("two_pc_probe", d.out + "\n");
    logf("two pc: probe (%s): %d line(s)%s -> %s%s", why, d.lines, d.cut ? " (cut)" : "", path_of("two_pc_probe").c_str(), ok ? "" : ": NOT WRITTEN");
}

// Seated at a booth of a room: the room and the booth sat at (GetSitBoothInfo: a reference, or a struct's bytes), 0 when not seated
uint64_t seat_key() {
    Obj* crm = singleton("app.CustomRoomManager");
    if (!alive(crm)) return 0;
    TD* td = crm->get_type_definition();
    static TD* seen_td = nullptr;
    static API::Field* ri = nullptr;
    static Method* me = nullptr;
    if (td != seen_td) { seen_td = td; ri = field_of(td, "RoomInfo"); me = method_of(td, "GetSitBoothInfo", 0); }
    const uintptr_t room = ri ? reinterpret_cast<uintptr_t>(*static_cast<Obj**>(ri->get_data_raw(crm, false))) : 0;
    if (!room || !me) return 0;
    const Ret r = call(me, crm);
    if (r.exception_thrown) return 0;
    TD* rt = me->get_return_type();
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](const void* p, size_t n) { for (size_t i = 0; i < n; ++i) { h ^= static_cast<const uint8_t*>(p)[i]; h *= 1099511628211ull; } };
    if (rt && rt->is_valuetype()) {
        const size_t n = std::min<size_t>(rt->get_valuetype_size(), r.bytes.size());
        if (std::all_of(r.bytes.begin(), r.bytes.begin() + static_cast<std::ptrdiff_t>(n), [](uint8_t b) { return b == 0; })) return 0;
        mix(r.bytes.data(), n);
    } else {
        if (!r.ptr) return 0;
        const uintptr_t p = reinterpret_cast<uintptr_t>(r.ptr);
        mix(&p, sizeof p);
    }
    mix(&room, sizeof room);
    return h ? h : 1;
}

}  // namespace

bool on() {
    if (g_broken) return false;
    int v = g_on.load(std::memory_order_relaxed);
    if (v < 0 || g_frames % 600 == 0) {
        const int was = v;
        v = costumes::two_pc_diag() || costumes::two_pc_vanilla() ? 1 : 0;      // (the 2-PC test's player without the mod writes it too)
        g_on.store(v);
        if (was != v && (was >= 0 || v))
            logf("two pc: two_pc_diag %s (settings.json%s): the sync log and the probe %s", v ? "on" : "off",
                 v && !costumes::two_pc_diag() ? ", two_pc_vanilla" : "", v ? "run" : "do not run");
    }
    return v > 0;
}

void frame() {
    ++g_frames;
    try {
        if (!on()) { g_seat_key = 0; return; }
        if (g_frames % 30) return;
        const uint64_t k = seat_key();
        if (k && k != g_seat_key) probe("seated at a booth of a room");
        g_seat_key = k;
    } catch (...) {
        logf("two pc: an exception in the seat probe: off until the game restarts");
        g_broken = true;
    }
}

void event(const std::string& line) {
    if (g_broken || !g_sync.live || g_on.load(std::memory_order_relaxed) <= 0) return;
    sync_line(line);
    ++g_sync.lines;
}

void battle(const Battle& b) {
    if (!on()) { sync_end("two_pc_diag off"); return; }
    try {
        // the probe: a Custom Room battle's start (its two fighters seen for the first time)
        if (b.present && b.online && b.custom_room && (b.pl[0] != g_probe_pl[0] || b.pl[1] != g_probe_pl[1])) {
            g_probe_pl[0] = b.pl[0];
            g_probe_pl[1] = b.pl[1];
            probe("a Custom Room battle starts");
        }
        if (!b.present) { g_probe_pl[0] = g_probe_pl[1] = 0; }
        // the sync log
        if (!b.present || !b.live_room) { sync_end(!b.present ? "the battle is over" : "not a live Test Room battle"); return; }
        if (!types()) return;
        if (g_sync.live && (g_sync.pl[0] != b.pl[0] || g_sync.pl[1] != b.pl[1])) sync_end("other fighters");
        Sample s;
        if (!read_sample(b, s)) return;
        const bool fend = fight_end_now();
        if (!g_sync.live) {
            g_sync.live = true;
            g_sync.pl[0] = b.pl[0];
            g_sync.pl[1] = b.pl[1];
            g_sync.fight = s.fight;
            g_sync.round = s.round;
            g_sync.fight_end = fend;
            sync_line(strf("BATTLE_START mode=%d online=%d N=%d P=%d X=%d RDR=%d bits=0x%08X bits_read=%d p1=%s p2=%s r=%d f=%u st=%s", b.mode,
                           b.online ? 1 : 0, b.n, b.p, b.x, b.r, b.bits, b.bits_ok ? 1 : 0, fighter_text(b.pl[0]).c_str(), fighter_text(b.pl[1]).c_str(),
                           s.round, s.frame, fight_text(s.fight).c_str()));
            logf("two pc: sync log started for this Test Room battle -> %s", path_of("two_pc").c_str());
        }
        if (s.fight != g_sync.fight) {
            sync_line(line_of("STATE", s) + " from=" + fight_text(g_sync.fight) + " to=" + fight_text(s.fight));
            ++g_sync.lines;
            g_sync.fight = s.fight;
        }
        if (s.round != g_sync.round) {
            sync_line(line_of("ROUND", s) + strf(" from=%d", g_sync.round));
            ++g_sync.lines;
            g_sync.round = s.round;
        }
        if (fend && !g_sync.fight_end) { sync_line(line_of("FIGHT_END", s)); ++g_sync.lines; }
        g_sync.fight_end = fend;
        if (due(g_sync.bucket, s.frame)) {
            sync_line(line_of("S", s));
            ++g_sync.lines;
            g_sync.bucket = bucket_of(s.frame);
        }
        g_sync.last = s;
        g_sync.have = true;
    } catch (...) {
        logf("two pc: an exception in the sync log: off until the game restarts");
        g_broken = true;
        g_sync = Sync{};
    }
}

}  // namespace slots::twopc
