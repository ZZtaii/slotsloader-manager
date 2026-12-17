// SF6 Slots -- native plugin: the Test Room's input handshake (Wael's GO 15/12). The rules, the pattern, the frames and why there:
// handshake_logic.hpp.
//
// The hooks, installed once (install_hooks), each a flag read and nothing more while no Test Room match waits for its decision:
//   - app.sCommand.UpdateCommandKey (pre; the command buffer's entry of a fighter, called by cPlayer.pl_input_main on every
//     simulated frame, an online rollback's frames simulated again included): on round 1's READY (BattleRound.RoundNo 0, sGame.
//     fight_st 3), for its fighter (workNo 0 / 1) at sGame.stage_timer: the command word and Dir, and that player's battle input
//     as the game holds it for that frame (gBattle.Input.StorageData.Info[workNo]: LocalPadNew, _InputNew, InputNew32, InputNow32;
//     15/12 21:02: the command word was neutral all through READY on both PCs). READ ONLY.
//   - via.network.BattleInput.getInput (pre / post, optional): the words the game asks through it, and its calls counted (none
//     offline, 15/12 21:34: the game's own reads go round the hookable entry). The mod never calls the BattleInput's methods
//     itself (15/12: a getter on a netcode input queue may pop or advance it), and has no field of it to read.
//   - via.network.BattleInput.updateInput (pre, both overloads: UInt32 and UInt32[]; the local input handed to the network, which
//     sends it and plays it back on both PCs on the same frame): on round 1's READY frames 20..39 of a Test Room match, this PC's
//     direction bits REPLACED by the pattern (handshake_logic.hpp's sent_dir), every other bit kept. Never in a replay, offline,
//     another mode, or with settings.json "two_pc_vanilla". The input's place in argv is read on the calls (the BattleInput
//     itself checked as `this` at argv[1], else argv[0]; 15/12 21:02: online the UInt32 overload's argv[1] was not the
//     BattleInput and its pattern reached neither PC; offline the UInt32[] one at argv[2] worked, 21:34); not recognised: nothing
//     written. Every word handed there on READY is kept (before / after, both slots of the array) with the first calls' raw argv.
//   - settings.json "hs_offline_test" (a test on one PC, never in a room): in an offline Versus, the same send and record on round
//     1's READY, the decision told and never applied; with no network there, the pattern also goes into the local player's
//     gBattle.Input.Info[i].LocalPadNew (FBattleInput.updateLocalPad post, updateBattleInput pre: optional hooks).
// The frame side (update, from throw_kd.cpp's step, game thread): the match's gate (handshake_logic.hpp's Gate), the decision at
// READY frame 150 from both histories, its log lines, the HANDSHAKE line of the 2-PC sync log, the check line when the match ends.
//
// By construction both PCs decide alike: the decision reads only the words the game simulated (the same confirmed inputs on both
// PCs once far past any rollback). A PC that cannot record (a hook missing, the battle seen late) never sends either, so the other
// PC never sees its pattern and decides "nothing" too.
#include "slots.hpp"
#include "handshake.hpp"
#include "handshake_logic.hpp"
#include "two_pc.hpp"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>

namespace slots::hs {
namespace {

constexpr uintptr_t kArrCount = 0x1C, kArrData = 0x20;     // a managed array: its length, its first element (throw_kd.cpp's)

std::string strf(const char* f, ...) {
    char buf[1024];
    va_list a;
    va_start(a, f);
    vsnprintf(buf, sizeof buf, f, a);
    va_end(a);
    return buf;
}
std::string td_name(TD* td) { return td ? td->get_full_name() : std::string("?"); }
int64_t read_sint(const void* p, int size) {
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
// An enum constant's value by name (its static field's initial value); false: not there
bool enum_value(TD* e, const char* name, int64_t& out) {
    const int sz = int_size(e);
    for (API::Field* f : e->get_fields())
        if (f && f->is_static() && f->get_name() && std::strcmp(f->get_name(), name) == 0)
            if (const void* d = f->get_init_data()) { out = read_sint(d, sz ? sz : 4); return true; }
    return false;
}

// ---- the battle's clock: round, fight_st, stage_timer (read in the hooks too: raw offsets, measured once on the game thread) ----
struct Types {
    bool ok = false;
    std::string why;
    API::Field* gb_game = nullptr, *gb_round = nullptr, *gb_rollback = nullptr;
    API::Field* stage = nullptr, *fight = nullptr, *round_no = nullptr, *buff_size = nullptr;
    int fight_size = 0, round_size = 0;
    int key_arg = 2, send_arg = 2, get_arg = 2;    // the hooked methods' first argument in argv (1 when static)
    int key_hooks = 0, send_u32 = 0, send_arr = 0, get_hooks = 0, inject_hooks = 0;
    TD* bi_td = nullptr;                           // via.network.BattleInput
} T;
std::atomic<uintptr_t> g_slot_game{0}, g_slot_round{0};     // the statics' slots
std::atomic<uint32_t> g_off_stage{0}, g_off_fight{0}, g_off_round{0};
std::atomic<bool> g_calibrated{false};

uintptr_t slot_value(uintptr_t slot) {
    uintptr_t v = 0;
    if (slot) std::memcpy(&v, reinterpret_cast<const void*>(slot), sizeof v);
    return v;
}
// Hooks and frame side alike, once calibrated: memory reads only
bool clock(int& round, int& fight, int& stage) {
    if (!g_calibrated.load(std::memory_order_acquire)) return false;
    const uintptr_t g = slot_value(g_slot_game.load(std::memory_order_relaxed)), r = slot_value(g_slot_round.load(std::memory_order_relaxed));
    if (!g || !r) return false;
    uint32_t st = 0;
    std::memcpy(&st, reinterpret_cast<const void*>(g + g_off_stage.load(std::memory_order_relaxed)), 4);
    stage = st > 0x7FFFFFFFu ? -1 : static_cast<int>(st);
    fight = static_cast<int>(read_sint(reinterpret_cast<const void*>(g + g_off_fight.load(std::memory_order_relaxed)), T.fight_size));
    round = static_cast<int>(read_sint(reinterpret_cast<const void*>(r + g_off_round.load(std::memory_order_relaxed)), T.round_size));
    return true;
}
// The game thread, the first time the battle's objects are there: the offsets as the type database hands the fields' addresses
void calibrate() {
    if (g_calibrated.load(std::memory_order_relaxed) || !T.ok) return;
    const uintptr_t gs = reinterpret_cast<uintptr_t>(T.gb_game->get_data_raw(nullptr, false));
    const uintptr_t rs = reinterpret_cast<uintptr_t>(T.gb_round->get_data_raw(nullptr, false));
    const uintptr_t g = slot_value(gs), r = slot_value(rs);
    if (!g || !r) return;
    void* go = reinterpret_cast<void*>(g);
    void* ro = reinterpret_cast<void*>(r);
    g_off_stage.store(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(T.stage->get_data_raw(go, false)) - g));
    g_off_fight.store(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(T.fight->get_data_raw(go, false)) - g));
    g_off_round.store(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(T.round_no->get_data_raw(ro, false)) - r));
    g_slot_game.store(gs);
    g_slot_round.store(rs);
    g_calibrated.store(true, std::memory_order_release);
    logf("handshake: the battle's clock read at sGame+0x%X (stage_timer), +0x%X (fight_st), BattleRound+0x%X (RoundNo)", g_off_stage.load(),
         g_off_fight.load(), g_off_round.load());
}

// ---- what the hooks keep (any thread: the simulation runs the fighters in parallel; each fighter its own row) ----
void calibrate_input();
std::atomic<bool> g_rec{false}, g_send{false};
std::atomic<uint32_t> g_flags_frame{0};                    // the frame the frame side last set them: older than kFlagsLive frames, off
constexpr uint32_t kFlagsLive = 3;                         // (the battle side no longer called: a battle over, another mode)
bool flags_live() { return g_frame - g_flags_frame.load(std::memory_order_relaxed) <= kFlagsLive; }
// The raw words kept per player and READY frame (the last simulated), 15/12 21:02's layers
constexpr int kRaw = 7;
enum { kRawCmd = 0, kRawDir, kRawNew, kRawNew32, kRawNow32, kRawLocal, kRawGet };
const char* const kRawName[kRaw] = { "UpdateCommandKey _Input", "UpdateCommandKey Dir", "Info._InputNew", "Info.InputNew32", "Info.InputNow32",
                                     "Info.LocalPadNew (this PC's pad: not shared)", "BattleInput.getInput (the game's calls)" };
std::atomic<uint32_t> g_w[kRaw][2][kFrames];
std::atomic<uint8_t> g_ws[kRaw][2][kFrames];
// This PC's words handed to via.network.BattleInput.updateInput per READY frame: the UInt32 overload's, the array's slots 0 / 1,
// before / after the mod; the calls a frame of each overload
enum { kSwU32In = 0, kSwU32Out, kSwA0In, kSwA0Out, kSwA1In, kSwA1Out, kSw };
const char* const kSwName[kSw] = { "updateInput(UInt32) before", "updateInput(UInt32) after", "updateInput(UInt32[]) slot 0 before",
                                   "updateInput(UInt32[]) slot 0 after", "updateInput(UInt32[]) slot 1 before", "updateInput(UInt32[]) slot 1 after" };
std::atomic<uint32_t> g_sw[kSw][kFrames];
std::atomic<uint8_t> g_sws[kSw][kFrames];
std::atomic<uint8_t> g_swc[2][kFrames];
void put_sw(int k, int f, uint32_t v) {
    g_sw[k][f].store(v, std::memory_order_relaxed);
    g_sws[k][f].store(1, std::memory_order_relaxed);
}
// The first calls' raw argv of each overload on round 1's READY (the input's place)
struct ArgDump { int stage = -1, argc = 0; uint64_t a[4] = {}; };
constexpr int kDumps = 3;
ArgDump g_dump[2][kDumps];
std::atomic<int> g_dump_n[2];
std::atomic<int> g_layout_miss[2];                         // calls whose BattleInput was not found in argv[0] / argv[1]
std::atomic<int> g_get_game{0};                           // getInput calls seen by its hook (the game's: the mod never calls it)
std::atomic<int> g_injected{0};                            // the offline test: LocalPadNew words written
std::atomic<bool> g_test{false};                           // the offline test (settings.json "hs_offline_test")
void put(int layer, int p, int f, uint32_t v) {
    g_w[layer][p][f].store(v, std::memory_order_relaxed);
    g_ws[layer][p][f].store(1, std::memory_order_relaxed);
}
std::atomic<uint32_t> g_rec_calls{0}, g_again{0};          // frames recorded, and recorded again (a rollback simulating them again)

// The battle input (gBattle.Input, app.FBattleInput): its Info array (one InputInfo a player), read raw in the hooks once its
// layout was read on the game thread (calibrate_input); the game's direction flags (FBattleInput.FLAG_UP / DOWN / LEFT / RIGHT)
struct InputLayout {
    uintptr_t slot = 0;                // gBattle.Input's static slot
    int o_storage = -1;                // FBattleInput.StorageData, Info's holder (-1: Info on FBattleInput itself)
    bool storage_vt = false;           // StorageData a struct (inline) or a class
    uint32_t o_info = 0;               // Info, in its holder
    bool vt = false;                   // InputInfo a struct (inline in the array) or a class
    uint32_t size = 0;                 // its size when a struct
    int o_local = -1, o_new = -1, o_new32 = -1, o_now32 = -1;   // -1: not a field (a getter of the game's): that layer not recorded
    int o_myid = -1, o_padid = -1, o_binput = -1, o_isnet = -1, o_iscpu = -1, o_isdummy = -1;   // optional (the log, the test's local pad)
    DirFlags flags;
    bool flags_read = false;
    std::string why;                   // not read yet / why not
} IL;
std::atomic<bool> g_in_ok{false};
std::atomic<uint32_t> g_fu{1}, g_fd{2}, g_fl{4}, g_fr{8};
DirFlags flags_now() {
    DirFlags f;
    f.u = g_fu.load(std::memory_order_relaxed);
    f.d = g_fd.load(std::memory_order_relaxed);
    f.l = g_fl.load(std::memory_order_relaxed);
    f.r = g_fr.load(std::memory_order_relaxed);
    return f;
}
uint32_t rd32(uintptr_t a) { uint32_t v = 0; std::memcpy(&v, reinterpret_cast<const void*>(a), 4); return v; }
uintptr_t rdp(uintptr_t a) { uintptr_t v = 0; std::memcpy(&v, reinterpret_cast<const void*>(a), sizeof v); return v; }
// A managed object at p (guarded: p may be anything a hook was handed)
bool managed_at(uintptr_t p) {
    if (p < 0x10000 || p > 0x00007FFFFFFFFFFFull || (p & 7)) return false;
    __try { return reinterpret_cast<Obj*>(p)->is_managed_object(); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
TD* type_at(uintptr_t p) {
    if (!managed_at(p)) return nullptr;
    __try { return reinterpret_cast<Obj*>(p)->get_type_definition(); } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}
// p is a via.network.BattleInput
bool is_bi(uintptr_t p) {
    TD* t = type_at(p);
    for (int i = 0; t && T.bi_td && i < 8; ++i, t = t->get_parent_type())
        if (t == T.bi_td) return true;
    return false;
}
// Info[p]'s address (0: not there)
uintptr_t info_at(int p) {
    if (!g_in_ok.load(std::memory_order_acquire) || p < 0) return 0;
    const uintptr_t in = slot_value(IL.slot);
    if (!in) return 0;
    uintptr_t base = in;
    if (IL.o_storage >= 0) base = IL.storage_vt ? in + static_cast<uint32_t>(IL.o_storage) : rdp(in + static_cast<uint32_t>(IL.o_storage));
    const uintptr_t arr = base ? rdp(base + IL.o_info) : 0;
    if (!arr) return 0;
    const int32_t n = static_cast<int32_t>(rd32(arr + kArrCount));
    if (p >= n || n > 16) return 0;
    return IL.vt ? arr + kArrData + static_cast<uintptr_t>(IL.size) * static_cast<uint32_t>(p) : rdp(arr + kArrData + 8u * static_cast<uint32_t>(p));
}
std::atomic<int> g_sent{0}, g_sent_first{-1}, g_sent_last{-1}, g_send_kind{0}, g_arr_len{-1}, g_send_calls{0};
std::atomic<uintptr_t> g_bi{0};                            // the via.network.BattleInput seen (its numbers for the log)

int pre_key(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (!g_rec.load(std::memory_order_relaxed) || argc <= T.key_arg + 1 || !flags_live()) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    const int work = static_cast<int32_t>(reinterpret_cast<uintptr_t>(argv[T.key_arg]) & 0xFFFFFFFFu);
    if (work < 0 || work > 1) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    int round = -1, fight = -1, stage = -1;
    if (!clock(round, fight, stage) || round != 0 || fight != kReady || stage < 0 || stage >= kFrames) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    const uint32_t input = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(argv[T.key_arg + 1]));
    if (g_ws[kRawCmd][work][stage].load(std::memory_order_relaxed)) g_again.fetch_add(1, std::memory_order_relaxed);
    else g_rec_calls.fetch_add(1, std::memory_order_relaxed);
    put(kRawCmd, work, stage, input);
    if (argc > T.key_arg + 2) put(kRawDir, work, stage, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(argv[T.key_arg + 2])));
    if (const uintptr_t e = info_at(work)) {
        if (IL.o_local >= 0) put(kRawLocal, work, stage, rd32(e + static_cast<uint32_t>(IL.o_local)));
        if (IL.o_new >= 0) put(kRawNew, work, stage, rd32(e + static_cast<uint32_t>(IL.o_new)));
        if (IL.o_new32 >= 0) put(kRawNew32, work, stage, rd32(e + static_cast<uint32_t>(IL.o_new32)));
        if (IL.o_now32 >= 0) put(kRawNow32, work, stage, rd32(e + static_cast<uint32_t>(IL.o_now32)));
    }
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}

// via.network.BattleInput.getInput(player_index): the network's word of players 0 / 1 on READY frames (READ ONLY)
thread_local int tl_get_p = -1, tl_get_f = -1;              // the call in progress on this thread (getInput calls nothing of ours)
int pre_get(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    tl_get_p = tl_get_f = -1;
    g_get_game.fetch_add(1, std::memory_order_relaxed);
    if (g_rec.load(std::memory_order_relaxed) && argc > T.get_arg && flags_live()) {
        int round = -1, fight = -1, stage = -1;
        const uint32_t idx = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(argv[T.get_arg]));
        if (idx < 2 && clock(round, fight, stage) && round == 0 && fight == kReady && stage >= 0 && stage < kFrames) {
            tl_get_p = static_cast<int>(idx);
            tl_get_f = stage;
        }
    }
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
void post_get(void** ret, REFrameworkTypeDefinitionHandle, unsigned long long) {
    const int p = tl_get_p, f = tl_get_f;
    tl_get_p = tl_get_f = -1;
    if (p >= 0 && f >= 0 && ret) put(kRawGet, p, f, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(*ret)));
}

// The send hooks: -1 nothing to send this call, else the direction (round 1's READY, the pattern's frames, a Test Room match);
// `stage` the READY frame (-1: not round 1's READY)
int send_dir_now(void** argv, int& stage) {
    int round = -1, fight = -1, st = -1;
    stage = -1;
    if (!clock(round, fight, st) || round != 0 || fight != kReady || st < 0 || st >= kFrames) return -1;
    stage = st;
    (void)argv;
    if (stage >= kSendFrom && stage <= kSendTo) g_send_calls.fetch_add(1, std::memory_order_relaxed);
    return g_send.load(std::memory_order_relaxed) ? sent_dir(stage) : -1;
}
// The overloads' input place in argv: `this` (the BattleInput) at argv[1] -> the input at argv[2]; at argv[0] -> argv[1]; read on
// the calls, kept once read; -1: not recognised on this call (nothing written)
std::atomic<int> g_in_at[2] = { -1, -1 };
int input_at(int kind, int argc, void** argv) {
    int at = g_in_at[kind].load(std::memory_order_relaxed);
    if (at < 0) {
        if (argc > 2 && is_bi(reinterpret_cast<uintptr_t>(argv[1]))) at = 2;
        else if (argc > 1 && is_bi(reinterpret_cast<uintptr_t>(argv[0]))) at = 1;
        if (at < 0) { g_layout_miss[kind].fetch_add(1, std::memory_order_relaxed); return -1; }
        g_in_at[kind].store(at, std::memory_order_relaxed);
    }
    if (at >= argc) return -1;
    g_bi.store(reinterpret_cast<uintptr_t>(argv[at - 1]), std::memory_order_relaxed);
    return at;
}
void note_call(int kind, int stage, int argc, void** argv) {
    g_swc[kind][stage].fetch_add(1, std::memory_order_relaxed);
    const int i = g_dump_n[kind].fetch_add(1, std::memory_order_relaxed);
    if (i >= kDumps) return;
    ArgDump& d = g_dump[kind][i];
    d.stage = stage;
    d.argc = argc;
    for (int k = 0; k < 4; ++k) d.a[k] = k < argc ? reinterpret_cast<uintptr_t>(argv[k]) : 0;
}
void note_sent(int stage, int kind) {
    g_sent.fetch_add(1, std::memory_order_relaxed);
    int was = -1;
    g_sent_first.compare_exchange_strong(was, stage, std::memory_order_relaxed);
    g_sent_last.store(stage, std::memory_order_relaxed);
    g_send_kind.store(kind, std::memory_order_relaxed);
}
int pre_send_u32(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if ((!g_send.load(std::memory_order_relaxed) && !g_rec.load(std::memory_order_relaxed)) || argc < 2 || !flags_live())
        return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    int stage = -1;
    const int d = send_dir_now(argv, stage);
    if (stage < 0) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    note_call(0, stage, argc, argv);
    const int at = input_at(0, argc, argv);
    if (at < 0) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    uint64_t v = reinterpret_cast<uintptr_t>(argv[at]);
    const uint32_t was = static_cast<uint32_t>(v);
    if (d >= 0) {
        v = (v & 0xFFFFFFFF00000000ull) | with_dir_f(was, d, flags_now());
        argv[at] = reinterpret_cast<void*>(static_cast<uintptr_t>(v));
        note_sent(stage, 1);
    }
    put_sw(kSwU32In, stage, was);
    put_sw(kSwU32Out, stage, static_cast<uint32_t>(v));
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
int pre_send_arr(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if ((!g_send.load(std::memory_order_relaxed) && !g_rec.load(std::memory_order_relaxed)) || !flags_live())
        return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    int stage = -1;
    const int d = send_dir_now(argv, stage);
    if (stage < 0) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    note_call(1, stage, argc, argv);
    const int at = input_at(1, argc, argv);
    if (at < 0 || !managed_at(reinterpret_cast<uintptr_t>(argv[at]))) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    const uintptr_t a = reinterpret_cast<uintptr_t>(argv[at]);
    int32_t n = 0;
    std::memcpy(&n, reinterpret_cast<const void*>(a + kArrCount), 4);
    g_arr_len.store(n, std::memory_order_relaxed);
    if (n <= 0 || n > 8) return REFRAMEWORK_HOOK_CALL_ORIGINAL;   // (not an input array as read: left alone, told)
    const uint32_t was0 = rd32(a + kArrData), was1 = n > 1 ? rd32(a + kArrData + 4) : 0;
    if (d >= 0) {
        const DirFlags fl = flags_now();
        for (int32_t i = 0; i < n; ++i) {                          // every slot: in an online match only this PC's is sent
            uint32_t w = 0;
            void* slot = reinterpret_cast<void*>(a + kArrData + 4u * static_cast<uint32_t>(i));
            std::memcpy(&w, slot, 4);
            w = with_dir_f(w, d, fl);
            std::memcpy(slot, &w, 4);
        }
        note_sent(stage, 2);
    }
    put_sw(kSwA0In, stage, was0);
    put_sw(kSwA0Out, stage, rd32(a + kArrData));
    if (n > 1) {
        put_sw(kSwA1In, stage, was1);
        put_sw(kSwA1Out, stage, rd32(a + kArrData + 4));
    }
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
// The offline test only (no network there): the pattern also written into the local player's LocalPadNew (every Info of a pad
// player: not a CPU, a dummy or the network's), before the battle input is made of it
int inject_local() {
    if (!g_test.load(std::memory_order_relaxed) || !g_send.load(std::memory_order_relaxed) || !flags_live() || !g_in_ok.load(std::memory_order_acquire) ||
        IL.o_local < 0)
        return 0;
    int round = -1, fight = -1, stage = -1;
    if (!clock(round, fight, stage) || round != 0 || fight != kReady) return 0;
    const int d = sent_dir(stage);
    if (d < 0) return 0;
    const DirFlags fl = flags_now();
    int n = 0;
    for (int p = 0; p < 2; ++p) {
        const uintptr_t e = info_at(p);
        if (!e) continue;
        auto flag = [&](int off) { return off >= 0 && *reinterpret_cast<const uint8_t*>(e + static_cast<uint32_t>(off)) != 0; };
        if (flag(IL.o_iscpu) || flag(IL.o_isdummy) || flag(IL.o_isnet)) continue;
        uint32_t* w = reinterpret_cast<uint32_t*>(e + static_cast<uint32_t>(IL.o_local));
        *w = with_dir_f(*w, d, fl);
        ++n;
    }
    if (n) g_injected.fetch_add(n, std::memory_order_relaxed);
    return n;
}
int pre_inject(int, void**, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    inject_local();
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
void post_inject(void**, REFrameworkTypeDefinitionHandle, unsigned long long) { inject_local(); }
void post_none(void**, REFrameworkTypeDefinitionHandle, unsigned long long) {}
int pre_none(int, void**, REFrameworkTypeDefinitionHandle*, unsigned long long) { return REFRAMEWORK_HOOK_CALL_ORIGINAL; }

// ---- the frame side (game thread) ----
bool g_ready = false;                  // types and both hooks in
bool g_said_off = false;
bool g_broken = false;                 // an exception: off until the game restarts (nothing applies in a Test Room from then on)
Gate g_gate;
bool g_vanilla = false;
bool g_said_arm = false, g_said_sent = false;
Verdict g_verdict;
int g_dec_round = -1, g_dec_fight = -1, g_dec_stage = -1;
std::string g_sent_text;

const char* pattern_names() { return "U D R L DL DR UL UR D R"; }

// gBattle.Input's Info layout and the game's direction flags, the first battle frame they are there (game thread)
TD* g_fbi = nullptr;
API::Field* g_gb_input = nullptr;
int g_in_tries = 0;
void calibrate_input() {
    if (g_in_ok.load() || !g_fbi || !g_gb_input || g_in_tries > 600) return;
    ++g_in_tries;
    auto why = [](const std::string& w) { IL.why = w; return; };
    const uintptr_t slot = reinterpret_cast<uintptr_t>(g_gb_input->get_data_raw(nullptr, false));
    const uintptr_t in = slot_value(slot);
    if (!in) return why("gBattle.Input null");
    InputLayout L;
    L.slot = slot;
    // Info: a field of FBattleInput, else of its StorageData (15/12 21:34: not FBattleInput's; gBattle.Input.StorageData.Info is
    // Custom Combos' path, cc_exbar.hpp)
    uintptr_t base = in;
    API::Field* info = field_of(g_fbi, "Info");
    if (!info) {
        API::Field* st = field_of(g_fbi, "StorageData");
        if (!st) st = field_of(g_fbi, "<StorageData>k__BackingField");
        TD* stt = st ? st->get_type() : nullptr;
        if (!st || !stt) return why("FBattleInput: neither Info nor StorageData is a field");
        L.storage_vt = stt->is_valuetype();
        const uintptr_t sa = reinterpret_cast<uintptr_t>(st->get_data_raw(reinterpret_cast<void*>(in), false));
        if (!sa || sa < in) return why("FBattleInput.StorageData not read");
        L.o_storage = static_cast<int>(sa - in);
        base = L.storage_vt ? sa : rdp(sa);
        if (!base) return why("FBattleInput.StorageData null");
        info = field_of(stt, "Info");
        if (!info) info = field_of(stt, "<Info>k__BackingField");
        if (!info) return why(strf("%s: Info is not a field", td_name(stt).c_str()));
    }
    const uintptr_t info_addr = reinterpret_cast<uintptr_t>(info->get_data_raw(reinterpret_cast<void*>(base), L.o_storage >= 0 && L.storage_vt));
    if (!info_addr || info_addr < base) return why("Info not read");
    L.o_info = static_cast<uint32_t>(info_addr - base);
    const uintptr_t arr = rdp(info_addr);
    if (!arr) return why("Info null");
    const int32_t n = static_cast<int32_t>(rd32(arr + kArrCount));
    if (n < 2 || n > 16) return why(strf("Info: %d element(s)", n));
    TD* el = api().tdb()->find_type("app.FBattleInput.InputInfo");
    if (!el) el = api().tdb()->find_type("app.FBattleInput+InputInfo");
    if (!el) el = type_at(rdp(arr + kArrData));               // (its elements objects: their own type)
    if (!el) return why("Info's element type (app.FBattleInput.InputInfo) not found");
    L.vt = el->is_valuetype();
    L.size = L.vt ? el->get_valuetype_size() : 0;
    const uintptr_t e0 = L.vt ? arr + kArrData : rdp(arr + kArrData);
    if (!e0 || (L.vt && !L.size)) return why("FBattleInput.Info[0] not read");
    auto off = [&](const char* name, int& out, int bytes) {
        API::Field* f = field_of(el, name);
        if (!f) f = field_of(el, (std::string("<") + name + ">k__BackingField").c_str());
        if (!f || (bytes && int_size(f->get_type()) != bytes && !(bytes == 4 && f->get_type() && f->get_type()->is_valuetype()))) return false;
        const uintptr_t a = reinterpret_cast<uintptr_t>(f->get_data_raw(reinterpret_cast<void*>(e0), L.vt));
        if (!a || a < e0) return false;
        out = static_cast<int>(a - e0);
        return true;
    };
    int ol = -1, on = -1, o32 = -1, onow = -1;
    off("LocalPadNew", ol, 4);
    off("InputNew32", o32, 4);
    off("InputNow32", onow, 4);
    if (off("_InputNew", on, 4)) {                   // a U32 (u32 / u16_0 / u16_2): its u32 inside the struct; a class: not read
        TD* ut = nullptr;
        if (API::Field* f = field_of(el, "_InputNew")) ut = f->get_type();
        if (!ut || !ut->is_valuetype()) on = -1;
        else if (API::Field* fu = field_of(ut, "u32")) {
            const uintptr_t ub = e0 + static_cast<uint32_t>(on);
            const uintptr_t a = reinterpret_cast<uintptr_t>(fu->get_data_raw(reinterpret_cast<void*>(ub), true));
            if (a >= ub && a - ub < 8) on += static_cast<int>(a - ub);
        }
    }
    if (ol < 0 && on < 0 && o32 < 0 && onow < 0) return why("InputInfo: none of LocalPadNew / _InputNew / InputNew32 / InputNow32 is a field");
    L.o_local = ol;
    L.o_new = on;
    L.o_new32 = o32;
    L.o_now32 = onow;
    off("MyID", L.o_myid, 4);
    off("PadID", L.o_padid, 4);
    off("BInputID", L.o_binput, 4);
    off("IsNetwork", L.o_isnet, 1);
    off("IsCPU", L.o_iscpu, 1);
    off("IsDummy", L.o_isdummy, 1);
    // the game's direction flags (static fields; their value as the game holds them now)
    uint32_t fv[4] = {};
    const char* fn[4] = { "FLAG_UP", "FLAG_DOWN", "FLAG_LEFT", "FLAG_RIGHT" };
    bool all = true;
    for (int i = 0; i < 4; ++i) {
        API::Field* f = g_fbi->find_field(fn[i]);
        const void* d = f ? f->get_init_data() : nullptr;                     // a constant: its value; else the static as it is now
        if (!d && f && f->is_static() && !f->is_literal()) d = f->get_data_raw(nullptr, false);
        if (d) std::memcpy(&fv[i], d, 4);
        else all = false;
    }
    DirFlags fl;
    fl.u = fv[0]; fl.d = fv[1]; fl.l = fv[2]; fl.r = fv[3];
    L.flags_read = all && fl.usable();
    if (L.flags_read) L.flags = fl;
    const DirFlags use = L.flags;
    L.why.clear();
    IL = L;
    g_fu.store(use.u); g_fd.store(use.d); g_fl.store(use.l); g_fr.store(use.r);
    g_in_ok.store(true, std::memory_order_release);
    auto at = [](int o) { return o >= 0 ? strf("+0x%X", o) : std::string("not a field"); };
    logf("handshake: the battle input read at gBattle.Input%s.Info[player] (%d element(s), InputInfo a %s; LocalPadNew %s, _InputNew %s, "
         "InputNew32 %s, InputNow32 %s); the game's directions: %s", L.o_storage >= 0 ? ".StorageData" : "", n, L.vt ? strf("struct of %u bytes", L.size).c_str() : "class", at(L.o_local).c_str(),
         at(L.o_new).c_str(), at(L.o_new32).c_str(), at(L.o_now32).c_str(),
         L.flags_read ? strf("FLAG_UP 0x%X, DOWN 0x%X, LEFT 0x%X, RIGHT 0x%X", use.u, use.d, use.l, use.r).c_str()
                      : strf("FLAG_* not read as single bits (0x%X 0x%X 0x%X 0x%X): 1 2 4 8 used", fv[0], fv[1], fv[2], fv[3]).c_str());
}
// Info[0..1]'s ids, for the log
std::string info_ids() {
    if (!g_in_ok.load()) return "Info not read (" + (IL.why.empty() ? std::string("not tried") : IL.why) + ")";
    std::string s;
    for (int p = 0; p < 2; ++p) {
        const uintptr_t e = info_at(p);
        if (!e) { s += strf("%sInfo[%d] not there", p ? "; " : "", p); continue; }
        auto i32 = [&](int o) { return o >= 0 ? static_cast<int>(rd32(e + static_cast<uint32_t>(o))) : -99; };
        auto b = [&](int o) { return o >= 0 ? static_cast<int>(*reinterpret_cast<const uint8_t*>(e + static_cast<uint32_t>(o))) : -1; };
        s += strf("%sInfo[%d] MyID %d PadID %d BInputID %d IsNetwork %d IsCPU %d IsDummy %d", p ? "; " : "", p, i32(IL.o_myid), i32(IL.o_padid),
                  i32(IL.o_binput), b(IL.o_isnet), b(IL.o_iscpu), b(IL.o_isdummy));
    }
    return s;
}

// Small numbers of frames from..to as runs ("f16-19 3, f20 4"; '-' not read)
std::string int_runs(const int32_t* v, const uint8_t* seen, int from, int to, int32_t minus_frame = 0) {
    std::string s;
    int f = from;
    auto val = [&](int g) { return v[g] == INT32_MIN ? INT32_MIN : v[g] - minus_frame * g; };
    while (f <= to) {
        int g = f;
        while (g + 1 <= to && seen[g + 1] == seen[f] && (!seen[f] || val(g + 1) == val(f))) ++g;
        std::string r = g > f ? strf("f%d-%d ", f, g) : strf("f%d ", f);
        r += !seen[f] ? std::string("-") : val(f) == INT32_MIN ? std::string("?") : strf("%d", val(f));
        if (!s.empty()) s += ", ";
        s += r;
        f = g + 1;
    }
    return s;
}

bool g_test_match = false;             // the match armed is the offline test's (its lines say "handshake TEST")
const char* tag() { return g_test_match ? "handshake TEST" : "handshake"; }

void arm() {
    for (int l = 0; l < kRaw; ++l)
        for (int p = 0; p < 2; ++p)
            for (int f = 0; f < kFrames; ++f) { g_w[l][p][f].store(0, std::memory_order_relaxed); g_ws[l][p][f].store(0, std::memory_order_relaxed); }
    for (int k = 0; k < kSw; ++k)
        for (int f = 0; f < kFrames; ++f) { g_sw[k][f].store(0); g_sws[k][f].store(0); }
    for (int k = 0; k < 2; ++k) {
        for (int f = 0; f < kFrames; ++f) g_swc[k][f].store(0);
        g_dump_n[k].store(0);
        g_layout_miss[k].store(0);
    }
    g_get_game.store(0);
    g_injected.store(0);
    g_rec_calls.store(0);
    g_again.store(0);
    g_sent.store(0);
    g_sent_first.store(-1);
    g_sent_last.store(-1);
    g_send_kind.store(0);
    g_arr_len.store(-1);
    g_send_calls.store(0);
    g_vanilla = costumes::two_pc_vanilla();
    g_said_arm = g_said_sent = false;
    g_verdict = Verdict{};
    g_dec_round = g_dec_fight = g_dec_stage = -1;
    g_sent_text.clear();
}

std::string sent_text() {
    if (g_vanilla) return "none (two_pc_vanilla: a player without the mod)";
    if (!g_ready) return "none (the handshake is off)";
    if (!g_gate.from_start) return "none (this PC saw the match after its READY began)";
    const int n = g_sent.load(), calls = g_send_calls.load(), kind = g_send_kind.load(), len = g_arr_len.load();
    if (!n && len >= 0 && (len <= 0 || len > 8))
        return strf("NONE: via.network.BattleInput.updateInput(UInt32[]) held %d slot(s): not an input array as read, left alone", len);
    if (!n && g_test_match) return strf("no word through via.network.BattleInput.updateInput (%d call(s) on READY frames %d..%d: offline); %d LocalPadNew word(s) written",
                                        calls, kSendFrom, kSendTo, g_injected.load());
    if (!n && (g_layout_miss[0].load() || g_layout_miss[1].load()))
        return strf("NONE: via.network.BattleInput.updateInput called (%d call(s) on READY frames %d..%d) but the BattleInput was in neither argv[0] "
                    "nor argv[1] (UInt32 %d call(s), UInt32[] %d): its input's place not recognised, nothing written", calls, kSendFrom, kSendTo,
                    g_layout_miss[0].load(), g_layout_miss[1].load());
    if (!n) return strf("NONE: via.network.BattleInput.updateInput not called on READY frames %d..%d (%d call(s) there)", kSendFrom, kSendTo, calls);
    std::string s = strf("%d word(s) replaced on READY frames %d..%d (%s, %d frames each) through via.network.BattleInput.updateInput(%s)", n,
                         g_sent_first.load(), g_sent_last.load(), pattern_names(), kHold,
                         kind == 1 ? "UInt32" : kind == 2 ? strf("UInt32[], %d slot(s)", len).c_str() : "?");
    if (calls != kSteps * kHold) s += strf(" (%d call(s) on those frames, %d expected: one per frame)", calls, kSteps * kHold);
    if (g_test_match) s += strf("; %d LocalPadNew word(s) written", g_injected.load());
    return s;
}

std::string values_text(int n, int p, int x, int r) {
    return strf("Throw Knockdown -%d F, Throw Protection %s, Throw Distance %s, Parry Drive Rush Specials %s (the room's)", n < 0 ? 0 : n,
                p > 0 ? strf("%d F", p).c_str() : "Game", x > 0 ? strf("+%d cm", x).c_str() : "Game", r > 0 ? "Blocked" : "Game");
}

// The game's rollback and network numbers, for the log only (a field or getter missing: "?")
std::string net_text() {
    std::string s;
    if (T.gb_rollback && T.buff_size) {
        const uintptr_t rb = slot_value(reinterpret_cast<uintptr_t>(T.gb_rollback->get_data_raw(nullptr, false)));
        int32_t b = -1;
        if (rb) std::memcpy(&b, T.buff_size->get_data_raw(reinterpret_cast<void*>(rb), false), 4);
        s += strf("BattleRollback.m_buff_size %d", b);
    }
    return s.empty() ? std::string("not read") : s;
}

void decide_now(const Obs& o, bool late) {
    constexpr int kShown = kLayers + 2;               // the decision's layers, then the log's only: LocalPadNew, getInput (the game's)
    static History L[kShown][2];
    static const int kFrom[kShown] = { kRawCmd, kRawNew, kRawNew32, kRawNow32, kRawLocal, kRawGet };
    static const char* const kShownName[kShown] = { "UpdateCommandKey _Input", "Info._InputNew", "Info.InputNew32", "Info.InputNow32",
                                                    "Info.LocalPadNew (log)", "getInput, game (log)" };
    const DirFlags fl = flags_now();
    for (int i = 0; i < kShown; ++i)
        for (int p = 0; p < 2; ++p)
            for (int f = 0; f < kFrames; ++f) {
                const uint32_t w = g_w[kFrom[i]][p][f].load(std::memory_order_relaxed);
                L[i][p].seen[f] = g_ws[kFrom[i]][p][f].load(std::memory_order_relaxed);
                L[i][p].dir[f] = i == 0 ? static_cast<uint8_t>(w & 0xFu) : dir_of(w, fl);   // (the command word: its low 4 bits, as before)
            }
    g_verdict = decide_any(L, g_vanilla, g_ready);
    g_gate.settle(g_verdict.apply && !g_test_match, late);   // (the offline test: told, never applied)
    g_dec_round = o.round;
    g_dec_fight = o.fight;
    g_dec_stage = o.stage;
    if (!g_gate.have_room) return;                    // not a Test Room: nothing to say
    if (!g_said_sent) { g_sent_text = sent_text(); g_said_sent = true; logf("%s: the pattern sent: %s", tag(), g_sent_text.c_str()); }
    logf("%s: what the game simulated on round 1's READY, frames %d..%d, layer by layer (one hex digit a frame: 1 up, 2 down, 4 left, 8 right, "
         "'.' never simulated; %u frame(s) recorded, %u simulated again by a rollback):", tag(), kShowFrom, kShowTo, g_rec_calls.load(), g_again.load());
    for (int i = 0; i < kShown; ++i) {
        const Verdict lv = decide(L[i], false, true);
        for (int p = 0; p < 2; ++p)
            logf("%s:   %d %-24s P%d %s: %s", tag(), i, kShownName[i], p + 1, history_text(L[i][p]).c_str(), found_text(lv.f[p]).c_str());
    }
    {                                                 // the raw words, every Test Room match (15/12: one 2-PC match must tell everything)
        static uint32_t w[kFrames];
        static uint8_t sn[kFrames];
        for (int l = 0; l < kRaw; ++l)
            for (int p = 0; p < 2; ++p) {
                for (int f = 0; f < kFrames; ++f) { w[f] = g_w[l][p][f].load(std::memory_order_relaxed); sn[f] = g_ws[l][p][f].load(std::memory_order_relaxed); }
                logf("%s: raw %s P%d: %s", tag(), kRawName[l], p + 1, runs_text(w, sn, kShowFrom, kShowTo).c_str());
            }
        for (int k = 0; k < kSw; ++k) {
            for (int f = 0; f < kFrames; ++f) { w[f] = g_sw[k][f].load(std::memory_order_relaxed); sn[f] = g_sws[k][f].load(std::memory_order_relaxed); }
            logf("%s: raw this PC's %s: %s", tag(), kSwName[k], runs_text(w, sn, kShowFrom, kShowTo).c_str());
        }
        static int32_t c[kFrames];
        static uint8_t all[kFrames];
        std::memset(all, 1, sizeof all);
        for (int k = 0; k < 2; ++k) {
            for (int f = 0; f < kFrames; ++f) c[f] = g_swc[k][f].load(std::memory_order_relaxed);
            const int at = g_in_at[k].load();
            logf("%s: updateInput(%s): calls a frame %s; the input at %s; %d call(s) whose BattleInput was in neither argv[0] nor argv[1] "
                 "(nothing written then)", tag(), k ? "UInt32[]" : "UInt32", int_runs(c, all, kShowFrom, kShowTo).c_str(),
                 at < 0 ? "NOT RECOGNISED" : strf("argv[%d] (the BattleInput at argv[%d])", at, at - 1).c_str(), g_layout_miss[k].load());
            const int nd = g_dump_n[k].load() < kDumps ? g_dump_n[k].load() : kDumps;
            for (int i = 0; i < nd; ++i) {
                const ArgDump& d = g_dump[k][i];
                std::string a;
                for (int j = 0; j < 4 && j < d.argc; ++j)
                    a += strf("%s[%d] %016llX%s", j ? ", " : "", j, static_cast<unsigned long long>(d.a[j]),
                              is_bi(static_cast<uintptr_t>(d.a[j])) ? " (the BattleInput)" : managed_at(static_cast<uintptr_t>(d.a[j])) ? " (an object)" : "");
                logf("%s: updateInput(%s) call %d on READY frame %d: argc %d, argv %s", tag(), k ? "UInt32[]" : "UInt32", i + 1, d.stage, d.argc, a.c_str());
            }
        }
        logf("%s: BattleInput.getInput through its hook: %d call(s) by the game this match", tag(), g_get_game.load());
        logf("%s: %s; the offline test's LocalPadNew words written: %d", tag(), info_ids().c_str(), g_injected.load());
    }
    const std::string when = late ? strf("round %d, fight_st %d, frame %d: LATE, after round 1's READY", o.round + 1, o.fight, o.stage)
                                  : strf("round 1's READY frame %d, FIGHT at 190", o.stage);
    if (g_test_match)
        logf("%s: decision (%s): %s: %s (an offline test: nothing is ever applied)", tag(), when.c_str(),
             g_verdict.apply ? "WOULD APPLY" : "would apply nothing", g_verdict.why.c_str());
    else if (g_gate.applies())
        logf("handshake: decision (%s): APPLIED for the whole match: %s: %s", when.c_str(), g_verdict.why.c_str(),
             values_text(g_gate.n, g_gate.p, g_gate.x, g_gate.r).c_str());
    else
        logf("handshake: decision (%s): NOTHING APPLIED for the whole match: %s (the room's: %s)", when.c_str(), g_verdict.why.c_str(),
             values_text(g_gate.n, g_gate.p, g_gate.x, g_gate.r).c_str());
    if (late) logf("%s: WARNING: decided after round 1's READY: if the other PC decided in time, the two copies of the match may differ", tag());
    logf("%s: digest %08X (the other PC's must be the same); layer %d; the game's numbers: %s", tag(), g_verdict.digest, g_verdict.layer,
         net_text().c_str());
    if (!g_test_match)
        twopc::event(strf("HANDSHAKE applied=%d code=%s layer=%d p1=%d p2=%d digest=%08X late=%d r=%d f=%d st=%d", g_gate.applies() ? 1 : 0,
                          g_verdict.code, g_verdict.layer, g_verdict.f[0].start, g_verdict.f[1].start, g_verdict.digest, late ? 1 : 0, o.round,
                          o.stage, o.fight));
}

void check_line(const Gate& was, const Event& e) {
    if (!was.have_room) return;                       // not a Test Room
    if (!e.ended_decided) {
        if (e.ended_ready_seen) logf("%s check: %s before the decision (round 1's READY frame %d): nothing was applied", tag(), e.end_why, kDecideAt);
        return;
    }
    logf("%s check: %s: %s (%s), decided %s; the pattern sent: %s; frames recorded %u (%u simulated again); digest %08X (the other PC's "
         "must be the same)",
         tag(), e.end_why, was.apply ? "APPLIED" : "NOTHING APPLIED", g_verdict.why.c_str(),
         was.late ? strf("LATE (round %d, fight_st %d, frame %d)", g_dec_round + 1, g_dec_fight, g_dec_stage).c_str()
                  : strf("on round 1's READY frame %d", g_dec_stage).c_str(),
         g_sent_text.empty() ? sent_text().c_str() : g_sent_text.c_str(), g_rec_calls.load(), g_again.load(), g_verdict.digest);
}

}  // namespace

Out update(const Frame& f) {
    Out out;
    if (g_broken) {
        if (f.battle && f.room) { out.held = true; out.result = 0; out.why = "a Test Room, the handshake off (an exception): nothing applied online"; }
        return out;
    }
    try {
        if (!g_ready && f.battle && f.room && !g_said_off) {
            g_said_off = true;
            logf("handshake: OFF (%s): a live Test Room applies nothing", T.why.empty() ? "a hook is missing" : T.why.c_str());
        }
        if (f.battle) { calibrate(); calibrate_input(); }
        Obs o;
        o.battle = f.battle;
        o.pl0 = f.pl0;
        o.pl1 = f.pl1;
        o.room = f.room || f.test;                    // (the offline test: as a Test Room with nothing in it, never applied)
        o.n = f.test ? 0 : f.n;
        o.p = f.test ? 0 : f.p;
        o.x = f.test ? 0 : f.x;
        o.r = f.test ? 0 : f.r;
        if (f.battle) {
            int round = -1, fight = -1, stage = -1;
            if (clock(round, fight, stage)) { o.round = round; o.fight = fight; o.stage = stage; }
        }
        const Gate was = g_gate;
        const Event e = g_gate.step(o);
        if (e.end) check_line(was, e);
        if (e.arm) { arm(); g_test_match = f.test; }
        g_test.store(g_test_match && f.test, std::memory_order_relaxed);
        g_rec.store(g_gate.st == Gate::Wait && g_calibrated.load() && T.key_hooks > 0, std::memory_order_relaxed);
        g_send.store(g_ready && g_gate.may_send() && g_gate.have_room && !g_vanilla && g_calibrated.load(), std::memory_order_relaxed);
        g_flags_frame.store(g_frame, std::memory_order_relaxed);
        if (g_gate.st == Gate::Wait && g_gate.have_room && !g_said_arm) {
            g_said_arm = true;
            const char* what = g_test_match ? "an offline test battle (settings.json \"hs_offline_test\": nothing is ever applied)" : "a Test Room match";
            if (g_vanilla) logf("%s: %s: two_pc_vanilla (settings.json): this PC plays as a player without the mod: no pattern sent, nothing applied", tag(), what);
            else if (!g_ready) logf("%s: %s: the handshake is off: nothing applied", tag(), what);
            else if (!g_gate.from_start) logf("%s: %s first seen on round %d, fight_st %d, frame %d (after round 1's READY began): no pattern sent, nothing applied",
                                              tag(), what, o.round + 1, o.fight, o.stage);
            else logf("%s: %s: the pattern goes out on round 1's READY frames %d..%d (%s, %d frames each, directions only), "
                      "the decision at READY frame %d; until then nothing of the room applies", tag(), what, kSendFrom, kSendTo, pattern_names(), kHold, kDecideAt);
        }
        if (!g_said_sent && g_gate.st == Gate::Wait && g_gate.have_room && o.round == 0 && o.fight == kReady && o.stage > kSendTo + 2) {
            g_said_sent = true;
            g_sent_text = sent_text();
            logf("%s: the pattern sent: %s", tag(), g_sent_text.c_str());
        }
        if (e.decide) decide_now(o, e.late);
        if (f.test) return Out{};                     // the offline test: the battle's values never touched
        out.held = g_gate.st != Gate::Idle && g_gate.have_room;
        out.apply = g_gate.applies();
        if (out.apply) { out.n = g_gate.n; out.p = g_gate.p; out.x = g_gate.x; out.r = g_gate.r; }
        out.result = g_gate.st == Gate::Done ? (out.apply ? 1 : 0) : -1;
        out.why = g_gate.st == Gate::Wait ? "a Test Room match waiting for the input handshake (round 1's READY frame 150)"
                                          : "a Test Room match where the input handshake applied nothing";
        return out;
    } catch (...) {
        g_broken = true;
        g_rec.store(false);
        g_send.store(false);
        logf("handshake: an exception: off until the game restarts (a live Test Room applies nothing from now on)");
        out = Out{};
        if (f.battle && f.room) { out.held = true; out.result = 0; out.why = "a Test Room, the handshake off (an exception): nothing applied online"; }
        return out;
    }
}

void install_hooks() {
    try {
        auto* tdb = api().tdb();
        auto fail = [](const std::string& w) { if (T.why.empty()) T.why = w; };
        TD* gb = tdb->find_type("gBattle");
        TD* cmd = tdb->find_type("app.sCommand");
        TD* bi = tdb->find_type("via.network.BattleInput");
        if (!gb || !cmd || !bi) {
            fail(strf("a type is missing (gBattle %d, app.sCommand %d, via.network.BattleInput %d)", gb != nullptr, cmd != nullptr, bi != nullptr));
        } else {
            T.gb_game = gb->find_field("Game");
            T.gb_round = gb->find_field("Round");
            T.gb_rollback = gb->find_field("Rollback");
            if (!T.gb_game || !T.gb_round || !T.gb_game->is_static() || !T.gb_round->is_static()) fail("gBattle.Game / Round are not statics");
            TD* game = T.gb_game ? T.gb_game->get_type() : nullptr;
            TD* round = T.gb_round ? T.gb_round->get_type() : nullptr;
            TD* rb = T.gb_rollback ? T.gb_rollback->get_type() : nullptr;
            T.stage = game ? field_of(game, "stage_timer") : nullptr;
            T.fight = game ? field_of(game, "fight_st") : nullptr;
            T.round_no = round ? field_of(round, "RoundNo") : nullptr;
            T.buff_size = rb ? field_of(rb, "m_buff_size") : nullptr;
            if (!T.stage || td_name(T.stage->get_type()) != "System.UInt32") fail("sGame.stage_timer is not a UInt32");
            TD* fe = T.fight ? T.fight->get_type() : nullptr;
            T.fight_size = int_size(fe);
            T.round_size = T.round_no ? int_size(T.round_no->get_type()) : 0;
            if (!T.fight_size || !fe || !fe->is_enum()) fail("sGame.fight_st is not an enum");
            if (!T.round_size) fail("BattleRound.RoundNo is not an integer");
            if (fe && fe->is_enum()) {
                int64_t a = -1, r = -1, f = -1;
                if (!enum_value(fe, "APPEAR", a) || !enum_value(fe, "READY", r) || !enum_value(fe, "FINISH", f) || a != kAppear || r != kReady || f != kFinish)
                    fail(strf("FIGHT_ST not as read (APPEAR %lld, READY %lld, FINISH %lld; read 2, 3, 7)", static_cast<long long>(a), static_cast<long long>(r),
                              static_cast<long long>(f)));
            }
            if (T.buff_size && td_name(T.buff_size->get_type()) != "System.Int32") T.buff_size = nullptr;   // (the log only)
            Method* key = method_of(cmd, "UpdateCommandKey", 5);
            if (!key) fail("app.sCommand.UpdateCommandKey (5 arguments) is missing");
            else {
                const auto ps = key->get_params();
                if (ps.size() != 5 || td_name(reinterpret_cast<TD*>(ps[0].t)) != "System.Int32" || td_name(reinterpret_cast<TD*>(ps[1].t)) != "System.UInt32")
                    fail("app.sCommand.UpdateCommandKey's arguments are not (Int32 workNo, UInt32 input, ...)");
                T.key_arg = key->is_static() ? 1 : 2;
            }
            for (Method* m : bi->get_methods()) {
                if (!m || !m->get_name() || std::strcmp(m->get_name(), "updateInput") != 0 || m->get_num_params() != 1) continue;
                const auto ps = m->get_params();
                const std::string t = ps.size() == 1 ? td_name(reinterpret_cast<TD*>(ps[0].t)) : std::string("?");
                T.send_arg = m->is_static() ? 1 : 2;
                logf("handshake: via.network.BattleInput.updateInput(%s %s)%s", t.c_str(), ps.size() == 1 && ps[0].name ? ps[0].name : "?",
                     m->is_static() ? " static" : "");
                if (t == "System.UInt32") { m->add_hook(pre_send_u32, post_none, false); ++T.send_u32; }
                else if (t == "System.UInt32[]") { m->add_hook(pre_send_arr, post_none, false); ++T.send_arr; }
                else logf("handshake: via.network.BattleInput.updateInput(%s): not hooked", t.c_str());
            }
            if (!T.send_u32 && !T.send_arr) fail("via.network.BattleInput.updateInput (UInt32 / UInt32[]) is missing");
            if (T.why.empty() && key) { key->add_hook(pre_key, post_none, false); T.key_hooks = 1; }
            // the layers (15/12 21:02, optional: a missing one leaves its layer unrecorded, said at start)
            if (T.why.empty()) {
                T.bi_td = bi;
                if (Method* g = method_of(bi, "getInput", 1)) { T.get_arg = g->is_static() ? 1 : 2; g->add_hook(pre_get, post_get, false); T.get_hooks = 1; }
                g_fbi = tdb->find_type("app.FBattleInput");
                g_gb_input = gb->find_field("Input");
                if (g_gb_input && !g_gb_input->is_static()) g_gb_input = nullptr;
                if (g_fbi) {
                    if (Method* m = method_of(g_fbi, "updateLocalPad", 0)) { m->add_hook(pre_none, post_inject, false); ++T.inject_hooks; }
                    if (Method* m = method_of(g_fbi, "updateBattleInput", 0)) { m->add_hook(pre_inject, post_none, false); ++T.inject_hooks; }
                }
                logf("handshake: the layers: BattleInput.getInput %s; gBattle.Input (app.FBattleInput) %s; the offline test's LocalPadNew hooks %d "
                     "(FBattleInput.updateLocalPad, updateBattleInput)", T.get_hooks ? "hooked" : "MISSING (its layer not recorded)",
                     g_fbi && g_gb_input ? "found (its Info read from the first battle)" : "MISSING (its layers not recorded)", T.inject_hooks);
            }
        }
    } catch (...) {
        if (T.why.empty()) T.why = "an exception while its hooks were installed";
    }
    T.ok = T.why.empty();
    g_ready = T.ok;
    // (a send hook with no record hook would let the other PC see this PC's pattern while this PC cannot: never armed then, g_ready false)
    if (g_ready)
        logf("handshake: ready (the record hook on app.sCommand.UpdateCommandKey; the send hook on via.network.BattleInput.updateInput: UInt32 x%d, "
             "UInt32[] x%d); a live Test Room applies its values only once both players' patterns are seen on round 1's READY",
             T.send_u32, T.send_arr);
    else
        logf("handshake: OFF (%s): a live Test Room applies nothing online", T.why.c_str());
}

}  // namespace slots::hs
