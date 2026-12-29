// SF6 Slots — native plugin: costume slots.
//
// What the costume loader's pak cannot do by itself, done where the game needs it:
//   - boot: the slots' colour records, their select screen data (with the colour squares the
//     loader computed), each character's carrier (carrier.hpp) with its colours and folder, once;
//   - ownership: every slot is owned (AddDlcSaveData), slots of removed mods are not; the game
//     clears DLC ownership at login, so it is given back after the title screen and whenever a
//     screen that lists outfits opens. A slot made from an outfit the player does not own (the game's own
//     list of the character's outfits says so) is not owned, the select screen and Battle Settings do not
//     list it: Manager mode as the Manager's fork does, normal mode while ownership.hpp kLimitToOwnedOutfits
//     is on (Wael 24/11/2026: on);
//   - online alias: Battle Settings keeps in the save what the network may hold (carrier.hpp decide: the
//     carrier, Outfit 1 unless another is asked for and owned, for a slot or an outfit the account does not really own,
//     true_owner.hpp; an outfit and a colour the account owns as they are, Wael 24/11/2026),
//     which is what other players see, and the slot chosen there as an intent; when the game asks for
//     the carrier's files for a match, the player's own fighter in the battle description gets the slot
//     as the game's own local costume override and the slot's files are asked for next to the
//     carrier's: that fighter is built from the slot, every other one from its own outfit, a mirror on
//     the carrier included (see "Online alias" below);
//   - Random: every character's Random outfit (random_logic.hpp) is never worn; a draw takes its place where the outfit
//     worn is decided (see "Random" below). The same for a Random colour of any outfit (the Color Mod's Random value).
// Everything starts from an event (see slots.hpp); nothing is watched in between.
#include "slots.hpp"
#include "slots_ui.hpp"
#include "rto.hpp"
#include "ownership.hpp"
#include "manager_marker.hpp"
#include "../../common/file_sha256.hpp"
#include "../../common/costume_slots_ini.hpp"
#include "../../common/manager_mode.hpp"
#include "../../common/outfit_display.hpp"
#include "alias_files.hpp"
#include "carrier.hpp"
#include "codecheck_rt.hpp"
#include "colormod_link.hpp"
#include "perf.hpp"
#include "profile_resend_logic.hpp"
#include "random_logic.hpp"
#include "replay_outfits.hpp"
#include "throw_kd_logic.hpp"
#include "raw_dr_logic.hpp"
#include "true_owner.hpp"
#include "vrival_logic.hpp"
#include "words.hpp"
#include "wjournal.hpp"

#include <algorithm>
#include <cstdio>
#include <deque>
#include <mutex>
#include <random>
#include <set>

namespace slots::costumes {
namespace {

const char* kRegistry = "reframework/data/SF6_Costumes_Data/registry.json";
const char* kOutfits  = "reframework/data/SF6_Costumes_Data/outfits.json";
const char* kState    = "reframework/data/SF6_CostumeSlots_data/state.json";
// The player's show=no per outfit (common/costume_slots_ini.hpp; written by the loader at each launch, read once at start)
const char* kSlotsIni = "reframework/costume_mods/costume_slots.ini";
// "FluffyReplaceOnly" (the same header): read once at start
const char* kModSettings = "reframework/costume_mods/settings.ini";

// ---- registry (written by the loader at every launch) ----
struct Slot {
    int fighter = 0, costume_no = 0, record_id = 0;
    int base = -1;                   // the outfit the mod was made for (costume number), -1 unknown
    std::string name, label;         // "Outfit II", the mod's name (log lines)
    bool nsfw = false;               // from costume_mods_nsfw: shown only while "Display NSFW Outfits" is on
    // show=no in costume_slots.ini: never shown (not owned, out of the game's lists, never drawn, never worn), its files and its
    // number kept; a choice of it stays and wears the carrier, as a slot made from an outfit the player does not own
    bool hidden = false;
    bool random = false;             // the character's Random outfit ("random": true): never worn, a draw takes its place
    bool told_hidden = false;
    bool has_sw = false;
    uint32_t sw[10][2] = {};
    bool sw_ok[10] = {};
};
std::vector<Slot> g_slots;                              // registry order (colour record ids depend on it)
std::map<int, std::map<int, size_t>> g_slot_of;         // fighter -> costume_no -> index
std::vector<int> g_fighters;

bool is_slot(int fid, int cos) {
    auto f = g_slot_of.find(fid);
    return f != g_slot_of.end() && f->second.count(cos);
}

// fighter -> its Random outfit's number (written once by load_registry, before the hooks: read from any thread)
std::map<int, int> g_random_no;
bool is_random(int fid, int cos) {
    auto r = g_random_no.find(fid);
    return r != g_random_no.end() && r->second == cos;
}
// One of our outfits a player can wear: a mod's (the Random outfit is never worn)
bool is_mod_slot(int fid, int cos) { return is_slot(fid, cos) && !is_random(fid, cos); }

// Whether the outfit each slot is made from is the player's, as the game answered (ownership.hpp)
ownership::Book g_book;

// Manager mode (common/manager_mode.hpp): the Slotsloader Manager installed this loader. The same answer as the
// loader's, from the same list (manager_installs.json) and this plugin's size and SHA-256 on disk. why: what decided
// (empty when there is no list).
bool g_managed = false;   // read once by init()
bool installed_by_manager(std::string& why) {
    why.clear();
    const std::string dir = std::string(manager_mode::kRecordDir) + "\\";
    const std::string text = read_file((dir + manager_mode::kRecordFile).c_str());
    if (text.empty()) return false;
    Json j;
    if (!json_parse(text, j) || j.kind != Json::Object) { why = "the list is not a JSON object"; return false; }
    std::vector<manager_mode::ListedFile> files;
    if (const Json* mods = j.get("mods"); mods && mods->kind == Json::Array)
        for (auto& m : mods->arr) {
            const Json* en = m.get("enabled");
            const bool on = !(en && en->kind == Json::Bool && !en->b);
            if (const Json* fs = m.get("files"); fs && fs->kind == Json::Array)
                for (auto& f : fs->arr) {
                    const Json* p = f.get("path");
                    const Json* sz = f.get("size");
                    const Json* sh = f.get("sha256");
                    files.push_back({ on, p ? p->as_str() : std::string(), sz && sz->kind == Json::Number && sz->num >= 0 ? (long long)sz->num : -1,
                                      sh && sh->kind == Json::String ? manager_mode::lower(sh->as_str()) : std::string() });
                }
        }
    const Json* fmt = j.get("format");
    const wchar_t* plugin = L"reframework\\plugins\\SF6_CostumeSlotsNative.dll";
    WIN32_FILE_ATTRIBUTE_DATA fa;
    const long long size = GetFileAttributesExW(plugin, GetFileExInfoStandard, &fa)
        ? (long long)((uint64_t(fa.nFileSizeHigh) << 32) | fa.nFileSizeLow) : -1;
    const manager_mode::Decision d = manager_mode::decide(fmt ? fmt->as_str() : std::string(), files, size,
                                                          [plugin] { return file_sha256::hex(plugin); });
    why = d.why;
    return d.manager;
}

// NSFW outfits (the registry's "nsfw" slots): shown only while settings.json's "display_nsfw" is true (off by
// default, also when the file is missing). Read at start and again, when the file changed, at every screen that
// lists outfits (no polling): a change takes effect there, without a relaunch.
const char* kSettings = "reframework/data/SF6_CostumeSlots_data/settings.json";
size_t g_nsfw_slots = 0;
bool g_show_nsfw = false;
uint64_t g_settings_stamp = 0;       // size and date of settings.json when read (0: never read / missing)
bool g_nsfw_apply = false;           // a change not applied yet (Battle Settings was open)
bool g_nsfw_row = false;             // the in-game row (nsfw_option.cpp) shows the setting: the file is followed even with no NSFW content
// The game's list of a fighter's outfits (CostumeInventory.GetCostumeNoList: character select screens, Battle Settings)
// leaves the NSFW outfits out while they are hidden (ownership::nsfw_drops: an unlock-all script keeps them in it
// whatever their ownership; 20/10, C. Viper's Lace lingerie still listed with the row Off). The hook runs on any
// thread: it reads g_nsfw_nos (written once by load_registry, before the hooks) and g_hide_nsfw only.
std::map<int, std::vector<uint32_t>> g_nsfw_nos;     // fighter -> its NSFW outfits' costume numbers
std::atomic<bool> g_hide_nsfw{true};                 // !g_show_nsfw
std::atomic<uint32_t> g_list_drops{0};               // NSFW and hidden outfits left out of the game's lists (log)
uint32_t g_list_drops_logged = 0;
void set_show_nsfw(bool on) { g_show_nsfw = on; g_hide_nsfw.store(!on, std::memory_order_relaxed); }
// The outfits costume_slots.ini hides (Slot::hidden): out of the same list, always (written once by load_registry, before the hooks)
std::map<int, std::vector<uint32_t>> g_hidden_nos;   // fighter -> its hidden outfits' costume numbers
size_t g_hidden_slots = 0;

bool visible(const Slot& s) {
    return !s.hidden && g_book.shown(s.fighter, s.base) && ownership::nsfw_shown(s.nsfw, g_show_nsfw);
}

// A slot of the registry the player sees: its outfit is the player's, or not known to be otherwise, and it is not
// an NSFW outfit while those are hidden
bool shown(int fid, int cos) {
    auto f = g_slot_of.find(fid);
    if (f == g_slot_of.end()) return false;
    auto c = f->second.find(cos);
    return c != f->second.end() && visible(g_slots[c->second]);
}
bool nsfw_hidden(int fid, int cos) {
    auto f = g_slot_of.find(fid);
    if (f == g_slot_of.end()) return false;
    auto c = f->second.find(cos);
    return c != f->second.end() && !ownership::nsfw_shown(g_slots[c->second].nsfw, g_show_nsfw);
}

// ---- intents (Battle Settings choices), state.json ----
struct Intent { int slot = 0; int color = -1; };       // slot 0: none
std::map<int, Intent> g_intent;
std::recursive_mutex g_alias_mx;       // the alias's state (see "Online alias") and Random's below: hooks and tick

// ---- Random (random_logic.hpp; see "Random" below), under g_alias_mx ----
// The game's outfits each character's Costume row lists that the game's costume table has (rnd::split_listed), read on the game
// thread offline (the screens that list outfits) and kept as numbers for the hooks that draw; the loader's outfits come from the
// registry at each draw (rand_outfits_of). No ownership limit (Wael 22/11): every mode, ranked included, draws from it.
std::map<int, std::vector<int>> g_rand_game;
std::map<int, std::vector<int>> g_rand_pool_seen;     // the last pools logged
std::map<int, std::vector<int>> g_rand_unknown_seen;  // the last numbers logged as known to nobody
// Every game outfit's colours in the game's table, owned or not (TableDataManager.GetFighterCostumeColors, read once a session)
std::map<std::pair<int, int>, std::vector<int>> g_rand_colours;
bool g_rand_colours_read = false;
std::map<int, rnd::Fighter> g_rand;    // per character: its rounds and Battle Settings' next draw (state.json "random")
// Replays' own rounds (Wael 10/11: "two separate rounds"): Replays > Settings' Random outfit and Random colours draw from them, the
// battles from g_rand (state.json "random_replay"; no next draw)
std::map<int, rnd::Fighter> g_rand_replay;
// Online: what the player's fighter wears for the set against the current opponent (taken at the match's first load)
struct RandSet { rnd::Draw set; bool bound = false, local = false; };   // local: worn on this PC only (the alias)
std::map<int, RandSet> g_rand_set;
std::map<int, rnd::Draw> g_rand_cset;  // the same for Battle Settings' Random colour: the set's outfit and colour
// The entry the Color Mod dresses on each battle side now (its scopes 3 / 4), as asked last: [1] P1, [2] P2
struct RandReq { int fid = -1, cos = -1; std::string id; };
RandReq g_rand_req[3];
std::atomic<bool> g_draw_hooks{false}; // the battle's loads are hooked (install_hooks): a Random colour can be drawn
std::atomic<bool> g_rand_dirty{false}; // a draw since state.json was written: the tick writes it (read without the lock)
std::mt19937 g_rng{ std::random_device{}() };
// A Battle Settings choice of a retouch's former outfit (runtime options): the retouch is an option of the game
// outfit it was made from (rto.cpp chose it for P1); the save gets that game outfit once it can be reached. Until
// then state.json keeps the former slot, so a session that ends before does it again.
struct ToGame { int costume = 0, color = -1, from = 0; };
std::map<int, ToGame> g_to_game;
// Outfits the loader numbered again because they became NSFW or stopped being NSFW (outfits.json "moved"):
// (fighter, old number) -> new number. A Battle Settings choice of the old number follows (load_state).
std::map<std::pair<int, int>, int> g_moved;

// ---- per character ----
struct Fighter {
    int carrier = -1;                // the alias's outfit (carrier.hpp), -1 not decided or none
    carrier::Own want_own = carrier::Own::Unknown;   // the account really owns the outfit asked for as the carrier (true_owner.hpp), as it was decided
    carrier::Deck deck;              // "Outfit Others See" on Random: the cards this character's carrier is drawn from (carrier::draw)
    bool draw_again = false;         // ... an online set was played with it: the next one gets another
    std::set<int> former;            // the outfits that were its carrier earlier in this session (stands_in)
    bool trouble = false;            // the carrier did not work out in this session: Outfit 1 (to_outfit1)
    bool left_out = false;           // no carrier: no alias for this character
    std::set<int> costumes;          // the character's own outfits in the game's costume table
    std::set<int> base_colors; int base_min = 0; bool base_known = false;   // the carrier's colours
    std::map<int, std::set<int>> colours;   // the colours of the outfits a carrier can be (the carrier's are copied above)
    std::vector<int> o1_colors;      // Outfit 1's colours (an NSFW outfit hidden goes back to it), empty: not known
};
std::map<int, Fighter> g_f;

// Carriers decided (g_carriers_done), from the game's costume table (g_table_ok) or, when the table
// gives no answer, from the folders of the scene
bool g_carriers_done = false, g_table_ok = false;
// The carrier the player chose (settings.json "online_outfit"): Outfit 1 to 4 or DriveTech, a costume number, or carrier::kRandom. A change is
// applied by the tick outside Battle Settings (g_carrier_apply): carriers decided again, saves moved (safety_net).
std::atomic<int> g_online_cos{ carrier::kOutfit1 };
std::atomic<bool> g_carrier_apply{ false };
carrier::Chances g_chances = carrier::kEven;   // "online_outfit_chances" (game thread)

// The fighter's carrier from the setting and whether the account owns that outfit, with its colours when they are known
void set_carrier(int fid);

int carrier_of(int fid) {
    auto it = g_f.find(fid);
    return it == g_f.end() ? -1 : it->second.carrier;
}
// What the save data holds while a slot is the intent: the carrier (Outfit 1 until it is decided: whether the account owns
// another is not known then, Wael 24/11/2026)
int save_cos_of(int fid) {
    int c = carrier_of(fid);
    return c >= 0 ? c : carrier::kOutfit1;
}

// Random: the cards the outfit others see is drawn from: what the character has and the account really owns, by the chances
std::vector<int> others_cards(int fid) {
    return carrier::cards(g_f[fid].costumes, g_chances, [fid](int c) { return trueown::outfit(fid, c); });
}
// `cos` stands in for the slot chosen: the carrier, or one it had earlier in this session. The training area the player comes back to
// after an online set was described with the one before; only the carrier is ever in the save, and in a description made from it, for a slot
bool stands_in(int fid, int cos) {
    auto it = g_f.find(fid);
    return it != g_f.end() && it->second.carrier >= 0 && (cos == it->second.carrier || it->second.former.count(cos) != 0);
}
void set_carrier(int fid) {
    Fighter& fr = g_f[fid];
    // another outfit than Outfit 1 only when the account really owns it (Wael 24/11/2026: "costume 1 ou drive tech selon le choix et dispo du costume")
    int want = fr.trouble ? carrier::kOutfit1 : g_online_cos.load();
    if (want == carrier::kRandom) {   // kept until a set was played with it, or the outfits it is drawn from changed (a purchase, the chances)
        const std::vector<int> cards = others_cards(fid);
        if (fr.draw_again || fr.deck.made_of != cards || fr.deck.last < 0)
            carrier::draw(fr.deck, cards, [](size_t n) { return std::uniform_int_distribution<size_t>(0, n - 1)(g_rng); });
        fr.draw_again = false;
        want = cards.empty() || fr.deck.last < 0 ? carrier::kOutfit1 : fr.deck.last;
    }
    fr.want_own = trueown::outfit(fid, want);
    const int was = fr.carrier;
    fr.carrier = carrier::owned_carrier(fr.costumes, want, fr.want_own);
    if (was >= 0 && was != fr.carrier) fr.former.insert(was);
    auto c = fr.colours.find(fr.carrier);
    fr.base_known = c != fr.colours.end() && !c->second.empty();
    fr.base_colors = fr.base_known ? c->second : std::set<int>{};
    fr.base_min = fr.base_known ? *c->second.begin() : 0;
}
// Something went wrong while another outfit than Outfit 1 stood in for `fid`'s slot. The battle goes on in what the match holds, whose
// files the game loads itself; from the next tick on the character is back on Outfit 1, as when no other is asked for, until the option
// changes or the game starts again. The other fighter always keeps the outfit its player chose: nothing of ours is ever put on it.
void to_outfit1(int fid, const char* why) {
    try {
        std::lock_guard lk(g_alias_mx);
        auto it = g_f.find(fid);
        if (it == g_f.end() || it->second.trouble || it->second.carrier <= carrier::kOutfit1) return;
        it->second.trouble = true;
        g_carrier_apply = true;
        logf("[F%d] Outfit Others See: %s did not work out (%s): Outfit 1 from the next battle on", fid, ownership::outfit_label(it->second.carrier).c_str(), why);
    } catch (...) {}
}
// Another outfit was chosen: another try for everybody
void forget_trouble() {
    std::lock_guard lk(g_alias_mx);
    for (auto& [fid, fr] : g_f) fr.trouble = false;
}
std::string carrier_name(int fid) { return ownership::outfit_label(save_cos_of(fid)); }

// ---- the network decision (carrier.hpp decide; Wael 24/11/2026: "quoi qu'il arrive on fait le spoof comme il faut en ligne") ----
// Outside Battle Settings the save holds what the network may hold, in every mode the save feeds: a slot is worn on this PC only
// over the carrier in Color 1 / 2 (as since 21/11, "tout spoof le costume 1 ou drive tech, couleur 1 ou 2"); a game outfit and a
// colour the account really owns (true_owner.hpp) are held as they are; one only an unlock-all script gives is worn on this PC
// only, the save holding the carrier (an outfit) or Color 1 (a colour); not known: Color 1 of the carrier. Every place that
// writes the save or a description for the network asks pick_for; what the player sees never changes (the real choice).
// Numbers only (trueown answers from what it read on the game thread): any thread.
bool unknown_outfit(int fid, int cos);
carrier::Pick pick_for(int fid, int cos, int col) {
    carrier::Ask a;
    a.costume = cos;
    a.colour = col;
    auto it = g_f.find(fid);
    if (it != g_f.end() && !it->second.left_out) {
        a.carrier = it->second.carrier;
        if (it->second.base_known) a.carrier_colours = &it->second.base_colors;
    }
    if (cos < 0 || unknown_outfit(fid, cos)) a.kind = carrier::Kind::NotKnown;
    else if (is_slot(fid, cos)) a.kind = carrier::Kind::Slot;   // the Random outfit included: one of ours, never sent
    else {
        a.kind = carrier::Kind::Game;
        a.outfit = trueown::outfit(fid, cos);
        if (col >= 2) a.colour_own = trueown::colour(fid, cos, col);
    }
    return carrier::decide(a);
}
// The network may hold outfit `cos` of `fid` as it is (in Color 1): Outfit 1, a game outfit the account really owns
bool outfit_sendable(int fid, int cos) { return pick_for(fid, cos, 0).net_cos == cos; }
// ... and that outfit in colour `col`
bool colour_sendable(int fid, int cos, int col) {
    const carrier::Pick p = pick_for(fid, cos, col);
    return p.net_cos == cos && p.net_col == col;
}
// The colour the save (and the network) holds for outfit `cos` worn in colour `col`
int net_col_of(int fid, int cos, int col) { return pick_for(fid, cos, col).net_col; }

// A game outfit of `fid` the network may not hold as it is (only an unlock-all script gives it, or whether the account owns it is
// not known; DriveTech included since 24/11/2026): worn by the alias, never held by the save outside the menu
bool alias_game(int fid, int cos) {
    if (cos <= 0 || is_slot(fid, cos)) return false;
    auto it = g_f.find(fid);
    return it != g_f.end() && it->second.carrier >= 0 && !it->second.left_out && it->second.costumes.count(cos) != 0
           && !outfit_sendable(fid, cos);
}
// An outfit the alias wears for `fid`: a slot the player sees, or one of the game's outfits above
bool wearable(int fid, int cos) { return is_slot(fid, cos) ? shown(fid, cos) : alias_game(fid, cos); }
// The colour the save (and the network) holds for a choice worn in colour `c`: Color 1 or 2 the carrier has
int net_colour_of(int fid, int c) {
    static const std::set<int> none;
    auto it = g_f.find(fid);
    return carrier::net_colour(c, it != g_f.end() && it->second.base_known ? it->second.base_colors : none);
}

// The carrier the save data was given in an earlier session (state.json "carrier"; DriveTech when
// it names none), to move a save that still holds it (carrier::stale)
std::map<int, int> g_saved_carrier;
int saved_carrier_of(int fid) {
    auto it = g_saved_carrier.find(fid);
    return it == g_saved_carrier.end() ? carrier::kDriveTech : it->second;
}

// The carriers in log lines: the setting's outfit, with the characters that wear another named
std::string carriers_text() {
    const int want = g_online_cos;
    std::string out;
    if (want == carrier::kRandom) {
        for (int fid : g_fighters) out += (out.empty() ? "" : ", ") + std::string("F") + std::to_string(fid) + " " + ownership::outfit_label(save_cos_of(fid));
        return "Random (" + out + ")";
    }
    for (int fid : g_fighters)
        if (int c = carrier_of(fid); c != want)
            out += (out.empty() ? "" : ", ") + (c < 0 ? std::string("none") : ownership::outfit_label(c)) + " for F" + std::to_string(fid);
    const std::string w = ownership::outfit_label(want);
    return out.empty() ? w : w + " (" + out + ")";
}

// ---- progress ----
bool g_boot_done = false;
uint32_t g_boot_last = 0;
bool g_bc_done = false, g_colors_done = false, g_ui_done = false;
bool g_owned_once = false;
// sweeps of stale ownership, once per session, a slice per frame
int g_revoke_cursor = -1;           // 5000..8199, -1 not started, -2 done
int g_color_cursor = -1;            // 6000..12999
Obj* g_color_dict = nullptr;
std::string g_color_delete;

// ---------------------------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------------------------

void load_registry() {
    Json j;
    if (!json_parse(read_file(kRegistry), j)) { logf("costumes: no registry"); return; }
    const Json* pos = j.get("possession");
    if (!pos || pos->kind != Json::Array) return;
    // No patch pak in the game folder at all: the loader's went too (deleted by hand, the loader itself no longer running). The
    // files the registry names are nowhere, and the game waits for ever for a fighter's files that are not there: no slot
    WIN32_FIND_DATAA found;
    const HANDLE paks = FindFirstFileA("re_chunk_000.pak.patch_*.pak", &found);
    if (paks != INVALID_HANDLE_VALUE) FindClose(paks);
    else if (GetLastError() == ERROR_FILE_NOT_FOUND) { logf("costumes: the registry names outfits but the game folder holds no patch pak: no slots"); return; }
    // The outfit each slot is made from: the registry's "slots" (fighter, original_costume_no,
    // new_costume_no), written by every version of the loader; its mod's name from outfits.json
    std::map<std::pair<int, int>, int> base_of;
    std::vector<costume_slots_ini::RegistrySlot> reg_slots;   // (their sections in costume_slots.ini)
    if (const Json* ss = j.get("slots"); ss && ss->kind == Json::Array)
        for (auto& e : ss->arr) {
            const Json* f = e.get("fighter"); const Json* o = e.get("original_costume_no"); const Json* n = e.get("new_costume_no");
            if (f && o && n) base_of[{static_cast<int>(f->as_int()), static_cast<int>(n->as_int())}] = static_cast<int>(o->as_int(-1));
            const Json* fd = e.get("fighter_dir"); const Json* m = e.get("mod_id");
            if (f && o && n && fd && m)
                reg_slots.push_back({ static_cast<int>(f->as_int()), static_cast<int>(n->as_int()), static_cast<int>(o->as_int(-1)),
                                      fd->as_str(), m->as_str() });
        }
    // show=no of costume_slots.ini (the loader wrote it at this launch; a line not understood is left out)
    const costume_slots_ini::Parsed ini = costume_slots_ini::parse(read_file(kSlotsIni));
    for (auto& b : ini.bad) logf("costumes: costume_slots.ini: line not understood, ignored: %s", b.c_str());
    const std::set<std::pair<int, int>> hidden_now = costume_slots_ini::hidden_outfits(reg_slots, ini);
    const bool replace_only = costume_slots_ini::replace_only(read_file(kModSettings));
    std::string hidden_list;
    std::map<std::pair<int, int>, std::string> label_of;
    std::set<std::pair<int, int>> from_fluffy;
    Json oj;
    if (json_parse(read_file(kOutfits), oj)) {
        if (const Json* os = oj.get("outfits"); os && os->kind == Json::Array)
            for (auto& e : os->arr) {
                const Json* f = e.get("fighter"); const Json* c = e.get("costume_no"); const Json* l = e.get("label");
                if (f && c && l) label_of[{static_cast<int>(f->as_int()), static_cast<int>(c->as_int())}] = l->as_str();
                if (const Json* src = e.get("source"); f && c && src && costume_slots_ini::fluffy_source(src->as_str()))
                    from_fluffy.insert({static_cast<int>(f->as_int()), static_cast<int>(c->as_int())});
            }
        if (const Json* mv = oj.get("moved"); mv && mv->kind == Json::Array)
            for (auto& e : mv->arr) {
                const Json* f = e.get("fighter"); const Json* a = e.get("from"); const Json* b = e.get("to");
                if (f && a && b) g_moved[{static_cast<int>(f->as_int()), static_cast<int>(a->as_int())}] = static_cast<int>(b->as_int());
            }
    }
    for (auto& e : pos->arr) {
        Slot s;
        const Json* f = e.get("fighter"); const Json* c = e.get("costume_no"); const Json* r = e.get("record_id");
        if (!f || !c) continue;
        s.fighter = static_cast<int>(f->as_int()); s.costume_no = static_cast<int>(c->as_int());
        s.record_id = r ? static_cast<int>(r->as_int()) : 0;
        if (s.fighter <= 0 || s.costume_no <= 0) continue;
        if (const Json* nm = e.get("name")) s.name = nm->as_str();
        if (const Json* ns = e.get("nsfw"); ns && ns->kind == Json::Bool && ns->b) {
            s.nsfw = true; ++g_nsfw_slots;
            g_nsfw_nos[s.fighter].push_back(static_cast<uint32_t>(s.costume_no));
        }
        if (auto b = base_of.find({s.fighter, s.costume_no}); b != base_of.end()) s.base = b->second;
        if (auto l = label_of.find({s.fighter, s.costume_no}); l != label_of.end()) s.label = l->second;
        // The Random outfit: a copy of Outfit 1 (owned as Outfit 1 is), never NSFW
        if (const Json* rn = e.get("random"); rn && rn->kind == Json::Bool && rn->b && !s.nsfw) {
            s.random = true;
            s.base = carrier::kOutfit1;
            g_random_no[s.fighter] = s.costume_no;
        }
        // A mod's outfit the player hid (the Random outfit has no section: never)
        const std::pair<int, int> at{s.fighter, s.costume_no};
        if (!s.random && (hidden_now.count(at) || (replace_only && from_fluffy.count(at)))) {
            s.hidden = true;
            ++g_hidden_slots;
            g_hidden_nos[s.fighter].push_back(static_cast<uint32_t>(s.costume_no));
            char b[32];
            snprintf(b, sizeof b, "F%d v%02d", s.fighter, s.costume_no);
            hidden_list += (hidden_list.empty() ? "" : ", ") + std::string(b) + (s.label.empty() ? std::string() : " (" + s.label + ")");
        }
        if (const Json* sw = e.get("swatches"); sw && sw->kind == Json::Array) {
            for (size_t i = 0; i < sw->arr.size() && i < 10; ++i) {
                auto& p = sw->arr[i];
                if (p.kind == Json::Array && p.arr.size() >= 2 && p.arr[0].kind == Json::Number && p.arr[1].kind == Json::Number) {
                    s.sw[i][0] = static_cast<uint32_t>(p.arr[0].num);
                    s.sw[i][1] = static_cast<uint32_t>(p.arr[1].num);
                    s.sw_ok[i] = true; s.has_sw = true;
                }
            }
        }
        if (!g_slot_of.count(s.fighter)) g_fighters.push_back(s.fighter);
        g_slot_of[s.fighter][s.costume_no] = g_slots.size();
        g_slots.push_back(s);
    }
    logf("costumes: %zu slots, %zu characters%s%s", g_slots.size(), g_fighters.size(),
         g_nsfw_slots ? (", " + std::to_string(g_nsfw_slots) + " NSFW").c_str() : "",
         g_random_no.empty() ? "" : (", a Random outfit for " + std::to_string(g_random_no.size()) + " of them").c_str());
    if (replace_only) logf("costumes: Fluffy's mods replace only (FluffyReplaceOnly=yes): %zu outfit(s) of theirs hidden", from_fluffy.size());
    if (g_hidden_slots)
        logf("costumes: %zu outfit%s hidden (show=no of costume_slots.ini, or Fluffy's): %s", g_hidden_slots, g_hidden_slots == 1 ? "" : "s", hidden_list.c_str());
}

// A fresh settings.json: every key with its default (select_options_*: rto_select.cpp, the costume options on the
// character select)
const char* kSettingsDefault = "{\n    \"display_nsfw\": false,\n    \"online_outfit\": \"Outfit 1\",\n"
                               "    \"select_options_button\": \"R2\",\n    \"select_options_button_v\": 2,\n    \"select_options_key\": \"C\"\n}\n";
// settings.json with one key set, the other keys kept as they are (json.cpp's json_with_key)
std::string settings_with(const char* key, const Json& v) { return json_with_key(read_file(kSettings), key, v, kSettingsDefault); }
std::string settings_with_nsfw(bool on) {
    Json v;
    v.kind = Json::Bool;
    v.b = on;
    return settings_with("display_nsfw", v);
}

// settings.json's date and size in one number (0: no file)
uint64_t settings_stamp() {
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (!GetFileAttributesExA(kSettings, GetFileExInfoStandard, &fa)) return 0;
    return ((uint64_t(fa.ftLastWriteTime.dwHighDateTime) << 32) | fa.ftLastWriteTime.dwLowDateTime) ^ fa.nFileSizeLow;
}
// Reads "display_nsfw" (false when the file or the key is missing) and "online_outfit" (carrier::wanted_of: "Outfit 2" to
// "Outfit 4", "DriveTech" or "Random", with "online_outfit_chances", else Outfit 1; a change is applied by the tick). Returns true when the NSFW setting changed.
bool read_nsfw_setting(const char* why) {
    const uint64_t st = settings_stamp();
    if (st && st == g_settings_stamp) return false;
    g_settings_stamp = st;
    bool on = false;
    int cos = carrier::kOutfit1;
    carrier::Chances chances = carrier::kEven;
    Json j;
    std::string text = st ? read_file(kSettings) : std::string();
    if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) text.erase(0, 3);   // saved by an editor with a BOM
    if (st && json_parse(text, j)) {
        if (const Json* d = j.get("display_nsfw"); d && d->kind == Json::Bool) on = d->b;
        if (const Json* o = j.get("online_outfit"); o && o->kind == Json::String) cos = carrier::wanted_of(o->s);
        if (const Json* c = j.get("online_outfit_chances"); c && c->kind == Json::Array) {
            std::vector<int> v;
            for (const Json& x : c->arr) v.push_back(x.kind == Json::Number ? static_cast<int>(x.as_int()) : 1);
            chances = carrier::chances_of(v);
        }
    }
    if (st && !text.empty()) {   // 18/12: the costume options' pad button R1 -> R2, once (marker select_options_button_v)
        std::string moved;
        if (json_migrate_select_button(text, moved) && write_file(kSettings, moved)) {
            g_settings_stamp = settings_stamp();
            logf("costumes: settings.json: select_options_button moved from R1 to R2 once (select_options_button_v: 2)");
        }
    }
    if (!st) {   // a fresh install: the file, so the setting can be found (off)
        CreateDirectoryA("reframework/data/SF6_CostumeSlots_data", nullptr);
        if (write_file(kSettings, kSettingsDefault)) g_settings_stamp = settings_stamp();
    }
    if (chances != g_chances) {
        g_chances = chances;
        if (cos == carrier::kRandom) g_carrier_apply = true;
    }
    if (cos != g_online_cos || std::strcmp(why, "start") == 0) {
        if (cos != g_online_cos) { forget_trouble(); g_carrier_apply = true; }
        g_online_cos = cos;
        logf("costumes: Outfit Others See: %s (%s)", carrier::wanted_text(cos).c_str(), why);
    }
    if (!g_nsfw_slots && !rto::nsfw_options() && !g_nsfw_row) return false;
    if (on == g_show_nsfw && std::strcmp(why, "start") != 0) return false;
    const bool changed = on != g_show_nsfw;
    set_show_nsfw(on);
    logf("costumes: Display NSFW Outfits %s (%s): %zu NSFW outfit%s %s%s", on ? "on" : "off", why, g_nsfw_slots,
         g_nsfw_slots == 1 ? "" : "s", on ? "shown" : "hidden", rto::nsfw_options() ? ", NSFW options too" : "");
    return changed;
}

bool g_after_title = false;             // the title screen was left (login) or a screen listing outfits opened
std::set<int> g_gone;                    // characters whose chosen outfit's mod is gone since the last run (load_state): safety_net
std::set<int> g_gone_done;               // those it has looked at: state.json still names the outfit until the player chooses another
void save_state();
void load_state() {
    Json j;
    if (!json_parse(read_file(kState), j)) return;
    // Random's rounds and next draws (a character without its Random outfit any more: its outfit draws dropped at the next
    // write; a Random colour needs none)
    for (auto& [fid, f] : rnd::parse_state(j.get("random"))) {
        if (!g_slot_of.count(fid)) continue;
        g_rand[fid] = f;
        if (!g_random_no.count(fid)) { g_rand[fid].outfits = rnd::Pool{}; g_rand[fid].next = rnd::Draw{}; }
    }
    for (auto& [fid, f] : rnd::parse_state(j.get("random_replay"))) {
        if (!g_slot_of.count(fid)) continue;
        g_rand_replay[fid] = f;
        g_rand_replay[fid].next = g_rand_replay[fid].next_colour = rnd::Draw{};
        if (!g_random_no.count(fid)) g_rand_replay[fid].outfits = rnd::Pool{};
    }
    const Json* fs = j.get("fighters");
    if (!fs || fs->kind != Json::Object) return;
    bool migrated = false;
    for (auto& [k, v] : fs->obj) {
        int fid = atoi(k.c_str());
        if (fid <= 0) continue;
        Intent in;
        if (const Json* s = v.get("slot"); s && s->kind == Json::Number) in.slot = static_cast<int>(s->num);
        if (const Json* c = v.get("color"); c && c->kind == Json::Number) in.color = static_cast<int>(c->num);
        if (const Json* c = v.get("carrier"); c && c->kind == Json::Number) g_saved_carrier[fid] = static_cast<int>(c->num);
        // A variant slot of a modular mod folded into one outfit with options (runtime options): the
        // choice moves to the kept slot, the variant's options become the P1 choice (rto.cpp)
        // An outfit numbered again (it became NSFW, or stopped being NSFW): the choice follows it
        if (in.slot && !is_slot(fid, in.slot))
            if (auto mv = g_moved.find({fid, in.slot}); mv != g_moved.end() && is_slot(fid, mv->second)) {
                logf("costumes: [F%d] Battle Settings outfit %d is now outfit %d (numbered again: NSFW outfits come after "
                     "the others)", fid, in.slot, mv->second);
                in.slot = mv->second;
                migrated = true;
            }
        if (in.slot && !is_slot(fid, in.slot)) {
            bool game = false;
            int kept = rto::migrate_former(fid, in.slot, &game);
            if (kept >= 0 && game) { g_to_game[fid] = {kept, in.color, in.slot}; in = Intent{}; }
            else if (kept > 0 && is_slot(fid, kept)) { in.slot = kept; migrated = true; }
        }
        // the slot's mod is gone; a game outfit (Outfit 2, 3...: numbered before the slots) stays, checked by wanted_slot
        // once the costume table is read (alias_game)
        if (in.slot && !is_slot(fid, in.slot)) {
            auto so = g_slot_of.find(fid);
            const bool game = in.slot > 0 && (so == g_slot_of.end() || so->second.empty() || in.slot < so->second.begin()->first);
            if (!game) { in = Intent{}; g_gone.insert(fid); }
        }
        g_intent[fid] = in;
    }
    rto::migration_done();
    if (migrated) save_state();
}

void save_state() {
    std::string o = "{\n    \"fighters\": {";
    bool first = true;
    for (auto& [fid, in] : g_intent) {
        char b[128], car[32] = "";
        // the carrier the save was given, when it is not DriveTech (what a file without it means: 1.14 and before)
        if (int sc = saved_carrier_of(fid); sc != carrier::kDriveTech) snprintf(car, sizeof car, ", \"carrier\": %d", sc);
        if (auto tg = g_to_game.find(fid); tg != g_to_game.end()) {   // not done yet: the former slot stays
            if (tg->second.color >= 0) snprintf(b, sizeof b, "%s\n        \"%d\": { \"slot\": %d, \"color\": %d%s }", first ? "" : ",", fid, tg->second.from, tg->second.color, car);
            else snprintf(b, sizeof b, "%s\n        \"%d\": { \"slot\": %d%s }", first ? "" : ",", fid, tg->second.from, car);
        } else if (in.slot) {
            if (in.color >= 0) snprintf(b, sizeof b, "%s\n        \"%d\": { \"slot\": %d, \"color\": %d%s }", first ? "" : ",", fid, in.slot, in.color, car);
            else snprintf(b, sizeof b, "%s\n        \"%d\": { \"slot\": %d%s }", first ? "" : ",", fid, in.slot, car);
        } else if (in.color >= 0) {
            snprintf(b, sizeof b, "%s\n        \"%d\": { \"slot\": false, \"color\": %d%s }", first ? "" : ",", fid, in.color, car);
        } else snprintf(b, sizeof b, "%s\n        \"%d\": { \"slot\": false%s }", first ? "" : ",", fid, car);
        o += b; first = false;
    }
    o += "\n    }";
    {
        std::lock_guard lk(g_alias_mx);            // the hooks draw (Random)
        const std::string r = rnd::state_json(g_rand, 4);
        if (r != "{}") o += ",\n    \"random\": " + r;
        const std::string rr = rnd::state_json(g_rand_replay, 4);
        if (rr != "{}") o += ",\n    \"random_replay\": " + rr;
        g_rand_dirty = false;
    }
    o += "\n}\n";
    { int64_t pt = perf::begin(); if (!write_file(kState, o)) logf("costumes: cannot write state.json"); perf::end(perf::StateWrite, pt); }
}

void set_intent_slot(int fid, int slot, const char* why) {
    auto& in = g_intent[fid];
    if (in.slot == slot) return;
    in.slot = slot;
    if (!slot) in.color = -1;
    save_state();
    logf("[F%d] intent slot = %d (%s)", fid, slot, why);
}
void set_intent_color(int fid, int color, const char* why) {
    auto& in = g_intent[fid];
    if (in.color == color) return;
    in.color = color;
    save_state();
    logf("[F%d] intent colour = %d (%s)", fid, color, why);
}

// ---------------------------------------------------------------------------------------------
// Scene folders
// ---------------------------------------------------------------------------------------------

Method *m_first_folder = nullptr, *m_f_child = nullptr, *m_f_next = nullptr, *m_f_path = nullptr;

bool cache_folder_methods() {
    if (m_f_path) return true;
    auto* tdb = api().tdb();
    auto* td_scene = tdb->find_type("via.Scene");
    auto* td_folder = tdb->find_type("via.Folder");
    if (!td_scene || !td_folder) return false;
    m_first_folder = method_of(td_scene, "get_FirstFolder", 0);
    m_f_child = method_of(td_folder, "get_Child", 0);
    m_f_next = method_of(td_folder, "get_Next", 0);
    m_f_path = method_of(td_folder, "get_Path", 0);
    return m_first_folder && m_f_child && m_f_next && m_f_path;
}

std::string fld_path(Obj* f) { return str(call_obj(m_f_path, f)); }

bool ends_with(const std::string& s, const std::string& sfx) {
    return sfx.size() <= s.size() && s.compare(s.size() - sfx.size(), sfx.size(), sfx) == 0;
}

template <typename Fn> void walk_folders(Obj* f, int depth, Fn&& fn) {
    if (!f || depth > 8) return;
    if (!fn(f)) return;
    walk_folders(call_obj(m_f_child, f), depth + 1, fn);
    walk_folders(call_obj(m_f_next, f), depth, fn);
}

// ---------------------------------------------------------------------------------------------
// Save data: MatchingFighterSetting entries of the characters that have slots
// ---------------------------------------------------------------------------------------------

std::map<int, Obj*> save_entries() {
    std::map<int, Obj*> out;
    auto* mgr = api().get_managed_singleton("app.SystemSaveManager");
    auto* data = mgr ? get_obj(mgr, "Data") : nullptr;
    auto* list = data ? get_obj(data, "MatchingFighterSetting") : nullptr;
    int n = list_count(list);
    for (int i = 0; i < n; ++i) {
        auto* e = list_item(list, i);
        int32_t fid = 0;
        if (e && get_i32(e, "FighterId", fid) && g_slot_of.count(fid)) out[fid] = e;
    }
    return out;
}
int get_cos(Obj* e) { int32_t v = -1; get_i32(e, "MatchingFighterCostume", v); return v; }
int get_col(Obj* e) { int32_t v = -1; get_i32(e, "MatchingFighterColor", v); return v; }
void set_cos(Obj* e, int v, int fid, const char* why) {
    int old_v = get_cos(e);
    if (old_v == v) return;
    set_i32(e, "MatchingFighterCostume", v);
    if (wjournal::on()) wjournal::log("SAVE obj=%p MatchingFighterCostume old=%d new=%d F%d (%s)", (void*)e, old_v, v, fid, why);
    logf("[F%d] save MatchingFighterCostume -> %d (%s)", fid, v, why);
}
void set_col(Obj* e, int v, int fid, const char* why) {
    int old_v = get_col(e);
    if (old_v == v) return;
    set_i32(e, "MatchingFighterColor", v);
    if (wjournal::on()) wjournal::log("SAVE obj=%p MatchingFighterColor old=%d new=%d F%d (%s)", (void*)e, old_v, v, fid, why);
    logf("[F%d] save MatchingFighterColor -> %d (%s)", fid, v, why);
}

// ---------------------------------------------------------------------------------------------
// Random (random_logic.hpp): the character's Random outfit is never worn, a draw takes its place
// ---------------------------------------------------------------------------------------------
//
// The pools: the game's outfits each character's Costume row lists (GetCostumeNoList, read on the game thread offline, at the
// screens that list outfits) that the game's costume table has, then the loader's outfits the player sees (the registry, at each
// draw), without the Random outfit and the NSFW outfits while they are hidden (checked again at each draw from the numbers
// load_registry kept and the atomic setting: the hooks draw). No ownership limit (Wael 22/11). A colour among every colour the
// drawn outfit has: for a game outfit its colour records in the game's table (TableDataManager.GetFighterCostumeColors, owned or
// not, once a session) and its Color row's; ours have 0-9 (insert_colors). Never through ColorInventory.GetColorList: the Color
// Mod follows the last list the game asked for (where its entries sit in the Color row), a list asked by us in between would move
// them.
//   - Picked on a select screen (Arcade, Training, Versus, Team Battle): drawn when the cursor lands on Random (pre_sel_setting),
//     written in the battle's description by post_select_desc; elsewhere offline, a FighterDesc in Random gets its draw (Costume,
//     Color) when the game asks for the fighters' files, before the VS screen and the fighters read the description; the request
//     in flight of the Random outfit's files asks for the drawn outfit's (its argument), and so does its unload later
//     (rand_on_load / _unload).
//   - Battle Settings (online, rooms, Battle Hub: the alias's modes): the intent is Random and its next draw is made at once
//     (before the profile the menu sends). Outfit 1 or DriveTech drawn is what the save holds outside the menu and in the profile,
//     in Color 1 / 2 (the opponent sees it); any other outfit leaves the carrier there and the alias wears it. A match's first
//     managed load of the player's fighter takes the next draw for the set (rand_bind; a rematch builds the fighters again without
//     asking for files) and makes the one after, which the save gets at the next profile built, select screen, or Battle Settings
//     opened (on_menu_open).
bool online_now();
Obj* costume_inventory();
std::vector<uint32_t> listed_outfits(Method* m_list, Obj* ci, int fid, bool* ok);
std::map<std::pair<int, int>, int> g_game_rid;    // (fighter, game outfit) -> its first costume record (read_carriers)

// An outfit the draws may take now (any thread: g_nsfw_nos and g_hidden_nos are written once by load_registry, g_hide_nsfw is
// atomic): never one costume_slots.ini hides
bool rand_allowed(int fid, int cos) {
    if (cos < 0 || is_random(fid, cos)) return false;
    if (auto h = g_hidden_nos.find(fid); h != g_hidden_nos.end()
        && std::find(h->second.begin(), h->second.end(), static_cast<uint32_t>(cos)) != h->second.end()) return false;
    if (!g_hide_nsfw.load(std::memory_order_relaxed)) return true;
    auto it = g_nsfw_nos.find(fid);
    return it == g_nsfw_nos.end() || std::find(it->second.begin(), it->second.end(), static_cast<uint32_t>(cos)) == it->second.end();
}
// The game's costume table has outfit `cos` of `fid` (read_carriers; true while the table is not known)
bool in_table(int fid, int cos) {
    if (!g_table_ok) return true;
    auto it = g_f.find(fid);
    // a fighter whose outfits were not read (the table is read for the fighters that have slots): not known, so never "unknown"
    if (it == g_f.end() || it->second.costumes.empty()) return true;
    return it->second.costumes.count(cos) != 0;
}
// A number neither one of the loader's outfits (registry.json) nor in the game's costume table: a pak another program left (seen
// 22/11: Ryu's "costume 16, 17, 18, 25", shown as "Outfit XX..." in Battle Settings). Never drawn, never held by the save outside
// the menu (the carrier takes its place). Not known while the table is not read.
bool unknown_outfit(int fid, int cos) { return cos >= 0 && g_table_ok && !is_slot(fid, cos) && !in_table(fid, cos); }
// The loader's outfits of `fid` the player sees now (registry.json; an NSFW one only while they are shown), Random left out
std::vector<int> rand_slots_of(int fid) {
    std::vector<int> v;
    if (auto f = g_slot_of.find(fid); f != g_slot_of.end())
        for (auto& [cos, i] : f->second)
            if (!g_slots[i].random && visible(g_slots[i])) v.push_back(cos);
    return v;
}
// The pool's outfits (rnd::pool_of): the game's the Costume row last listed (never read yet: Outfit 1 alone), then the loader's
// the player sees now (under g_alias_mx)
std::vector<int> rand_outfits_of(int fid) {
    auto it = g_rand_game.find(fid);
    return rnd::pool_of(it != g_rand_game.end() ? &it->second : nullptr, rand_slots_of(fid));
}
// A game outfit's colours as its Color row listed them when the game showed it (rand_seen_row: any outfit of any character)
std::map<std::pair<int, int>, std::vector<int>> g_row_colours;
// The colours an outfit has: a slot's 0-9 (insert_colors); a game outfit's every colour of the game's table, owned or not, and of
// its Color row (rnd::outfit_colours; Wael 22/11: no ownership limit). Empty: none known (the table not read, the row never seen).
std::vector<int> rand_colours_of(int fid, int cos) {
    if (is_mod_slot(fid, cos)) return { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
    static const std::vector<int> none;
    auto t = g_rand_colours.find({ fid, cos });
    auto r = g_row_colours.find({ fid, cos });
    return rnd::outfit_colours(t != g_rand_colours.end() ? t->second : none, r != g_row_colours.end() ? r->second : none);
}
// Every colour a draw of that outfit takes: its colours (rand_colours_of; none known: Color 1) and the Color Mod's RW / MC entries
// of it, when it can dress them in a battle (as numbers: rnd::entry_value). Under g_alias_mx (the Color Mod's lock is taken after
// it).
std::vector<int> rand_draw_colours_of(int fid, int cos) {
    std::vector<int> v = rand_colours_of(fid, cos);
    if (v.empty()) v.push_back(0);
    if (colormod::battle_ok())
        for (const auto& e : colormod::entries(fid, cos)) v.push_back(rnd::entry_value(e.id));
    return v;
}
// The Color Mod's entry a colour drawn stands for ("": a game colour, or an entry gone since)
std::string rand_entry_id(int fid, int cos, int v) {
    if (!rnd::is_entry(v)) return {};
    for (const auto& e : colormod::entries(fid, cos))
        if (rnd::entry_value(e.id) == v) return e.id;
    return {};
}
// A colour drawn in the log lines: "colour 3", "RW 2"
std::string rand_colour_name(int fid, int cos, int v) {
    if (!rnd::is_entry(v)) return "colour " + std::to_string(v);
    for (const auto& e : colormod::entries(fid, cos))
        if (rnd::entry_value(e.id) == v) return e.label;
    return "an entry gone since";
}
// The pool has it now: one of the loader's the player sees, or a game outfit the row listed (the row not read yet this session:
// a draw kept from the last one stays, unless nobody knows its number)
bool rand_listed(int fid, int cos) {
    if (is_slot(fid, cos)) return is_mod_slot(fid, cos) && shown(fid, cos);
    if (unknown_outfit(fid, cos)) return false;
    auto it = g_rand_game.find(fid);
    return it == g_rand_game.end() || std::find(it->second.begin(), it->second.end(), cos) != it->second.end();
}
std::string rand_name(int fid, int cos) {
    if (!is_mod_slot(fid, cos)) return ownership::outfit_label(cos);
    const Slot& s = g_slots[g_slot_of.find(fid)->second.find(cos)->second];
    char b[24];
    snprintf(b, sizeof b, "v%02d", cos);
    return b + (s.label.empty() ? std::string() : " (" + s.label + ")");
}
bool rand_intent(int fid) {
    auto in = g_intent.find(fid);
    return in != g_intent.end() && is_random(fid, in->second.slot);
}

// The player's own Random lists (random_list.json, written by the Slotsloader Manager; rnd::parse_lists): read again at a draw
// when the file changed (size and date), under g_alias_mx. An extra outfit is named by its mod in the file (registry.json).
const char* kRandomList = "reframework/data/SF6_CostumeSlots_data/random_list.json";
std::map<int, rnd::List> g_rand_lists;
uint64_t g_rand_list_stamp = 0;   // size and date of the file when read (0: none)
void rand_lists_refresh() {
    // Manager mode only (ZZtaii 27/11): only the Slotsloader Manager writes the file; outside it every character draws from
    // its pool, as before
    if (!g_managed) { g_rand_lists.clear(); g_rand_list_stamp = 0; return; }
    WIN32_FILE_ATTRIBUTE_DATA fa;
    const uint64_t st = GetFileAttributesExA(kRandomList, GetFileExInfoStandard, &fa)
        ? (((uint64_t(fa.ftLastWriteTime.dwHighDateTime) << 32) | fa.ftLastWriteTime.dwLowDateTime) ^ fa.nFileSizeLow) : 0;
    if (st == g_rand_list_stamp) return;
    g_rand_list_stamp = st;
    if (!st) {
        if (!g_rand_lists.empty()) logf("costumes: Random lists: random_list.json gone, every character draws from its pool");
        g_rand_lists.clear();
        return;
    }
    const std::vector<replay::RegSlot> reg = replay::parse_registry(read_file(kRegistry));
    g_rand_lists = rnd::parse_lists(read_file(kRandomList), [&reg](int fid, const std::string& mod, int cos, int base) {
        return replay::resolve_mod(reg, fid, mod, cos, base);
    });
    size_t items = 0;
    for (auto& [fid, l] : g_rand_lists) items += l.items.size();
    logf("costumes: Random lists: %zu character%s, %zu outfit%s (random_list.json)", g_rand_lists.size(),
         g_rand_lists.size() == 1 ? "" : "s", items, items == 1 ? "" : "s");
}

// A draw from the character's pool into the rounds `f` (the character's own, Replays' own, or a copy of them: a select screen's,
// rand_sel_draw), under g_alias_mx. `colour_ok(costume, colour)`: what the colour may be (a mirror's left out; none: any).
// A character with its own list (rand_lists_refresh) draws from it; nothing in it can be taken now: from the pool.
rnd::Draw rand_draw_on(rnd::Fighter& f, int fid, const char* why, const std::function<bool(int, int)>& colour_ok = nullptr) {
    const rnd::Rng rng = [] { return static_cast<uint32_t>(g_rng()); };
    const std::vector<int> outs = rand_outfits_of(fid);
    rand_lists_refresh();
    if (auto l = g_rand_lists.find(fid); l != g_rand_lists.end()) {
        const rnd::Draw d = rnd::draw_listed(f, l->second, [fid, &outs](int c) { return rand_allowed(fid, c) && rnd::has(outs, c); },
                                             [fid](int c) { return rand_draw_colours_of(fid, c); }, rng, colour_ok);
        if (d.valid()) {
            logf("[F%d] Random: %s %s drawn from the player's list (%s; place %d of %d, %s)", fid, rand_name(fid, d.costume).c_str(),
                 rand_colour_name(fid, d.costume, d.color).c_str(), why, d.pos + 1, rnd::list_places(l->second),
                 l->second.shuffle ? "shuffled" : "in order");
            return d;
        }
        logf("[F%d] Random: nothing in the player's list can be worn now, drawn from the pool (%s)", fid, why);
    }
    const rnd::Draw d = rnd::draw_outfit(f, outs, [fid](int c) { return rand_allowed(fid, c); },
                                         [fid](int c) { return rand_draw_colours_of(fid, c); }, rng, colour_ok);
    if (!d.valid()) { logf("[F%d] Random: nothing to draw, every outfit of the pool refused now (%s)", fid, why); return d; }
    size_t pool = 0;
    for (int c : outs) pool += rand_allowed(fid, c) ? 1 : 0;
    logf("[F%d] Random: %s %s drawn (%s; %zu of %zu outfits given in this round)", fid, rand_name(fid, d.costume).c_str(),
         rand_colour_name(fid, d.costume, d.color).c_str(), why, f.outfits.drawn.size(), pool);
    return d;
}
// A draw from the character's own rounds (replay: Replays' own), kept in state.json
rnd::Draw rand_draw(int fid, const char* why, const std::function<bool(int, int)>& colour_ok = nullptr, bool replay = false) {
    const rnd::Draw d = rand_draw_on(replay ? g_rand_replay[fid] : g_rand[fid], fid, why, colour_ok);
    if (d.valid()) g_rand_dirty = true;
    return d;
}
// A Random colour of outfit `cos` (the Color Mod's Random value), from that outfit's round (under g_alias_mx). `ok`: what it may
// be (a mirror's colour left out; none: any).
int rand_draw_colour(int fid, int cos, const rnd::Allowed& ok, const char* why, bool replay = false) {
    const rnd::Rng rng = [] { return static_cast<uint32_t>(g_rng()); };
    rnd::Fighter& f = replay ? g_rand_replay[fid] : g_rand[fid];
    const std::vector<int> cs = rand_draw_colours_of(fid, cos);
    const int v = rnd::draw_colour(f, cos, cs, ok, rng);
    g_rand_dirty = true;
    logf("[F%d] Random colour: %s of %s drawn (%s; %zu of %zu colours given in this round)", fid, rand_colour_name(fid, cos, v).c_str(),
         rand_name(fid, cos).c_str(), why, f.colours[cos].drawn.size(), cs.size());
    return v;
}
// Battle Settings' Random colour of outfit `cos`: its next colour, made again when it was another outfit's or its entry is gone
void rand_ensure_next_colour(int fid, int cos, const char* why) {
    rnd::Fighter& f = g_rand[fid];
    const rnd::Draw& n = f.next_colour;
    if (n.costume == cos && n.color >= 0 && (!rnd::is_entry(n.color) || !rand_entry_id(fid, cos, n.color).empty())) return;
    f.next_colour = { cos, rand_draw_colour(fid, cos, nullptr, why) };
}

// The Color Mod dresses an entry drawn on a battle side (its scopes 3 / 4) until the next battle's fighters are asked for
// (rand_clear_worn). A game colour drawn: nothing to ask (the game wears it). Under g_alias_mx. Asked every time (the request
// replaces the side's last one: the Color Mod may have dropped it since), logged when it changes.
void rand_wear_entry(int side, int fid, int cos, int v, const char* why) {
    if (!rnd::is_entry(v) || (side != 1 && side != 2)) return;
    const std::string id = rand_entry_id(fid, cos, v);
    RandReq& r = g_rand_req[side];
    if (id.empty()) { logf("[F%d] Random: the entry drawn for %s is gone: colour 02 (%s)", fid, rand_name(fid, cos).c_str(), why); return; }
    if (!colormod::request_battle(side, fid, cos, id)) { logf("[F%d] Random: the Color Mod refused the entry drawn: colour 02 (%s)", fid, why); return; }
    const bool again = r.fid == fid && r.cos == cos && r.id == id;
    r = { fid, cos, id };
    if (!again)
        logf("[F%d] Random: P%d wears %s of %s, dressed by the Color Mod (%s)", fid, side, rand_colour_name(fid, cos, v).c_str(),
             rand_name(fid, cos).c_str(), why);
}
void rand_clear_worn(const char* why) {
    if (g_rand_req[1].fid < 0 && g_rand_req[2].fid < 0) return;
    colormod::clear_battle();
    g_rand_req[1] = g_rand_req[2] = RandReq{};
    logf("costumes: Random: the entries drawn for the last battle are over (%s)", why);
}
// Battle Settings' Random: its next draw, made again when it is gone from the row or hidden (NSFW) (under g_alias_mx)
// A draw worn on this PC only (the alias), the save and the network holding the carrier: one of ours, or a game outfit the
// network may not hold (alias_game: only an unlock-all script gives it, or not known). A game outfit the account owns is held as
// it is (Outfit 1 always), in its colour when the network may hold it too (net_col_of, Wael 24/11/2026): another colour is worn
// on this PC over Color 1 (colour_only), never through the outfit's files asked for again.
bool rand_local(int fid, const rnd::Draw& d) {
    return d.valid() && (is_mod_slot(fid, d.costume) || alias_game(fid, d.costume));
}
void rand_ensure_next(int fid, const char* why) {
    rnd::Fighter& f = g_rand[fid];
    if (f.next.valid() && rand_allowed(fid, f.next.costume) && rand_listed(fid, f.next.costume)) {
        // its colour an entry the Color Mod no longer has (its pack removed): the colour drawn again, the outfit kept (only while the
        // Color Mod can say: one not linked yet has no entries at all)
        if (rnd::is_entry(f.next.color) && colormod::battle_ok() && rand_entry_id(fid, f.next.costume, f.next.color).empty()) {
            logf("[F%d] Random: the entry drawn with %s for the next set is gone: its colour is drawn again (%s)", fid,
                 rand_name(fid, f.next.costume).c_str(), why);
            f.next.color = rand_draw_colour(fid, f.next.costume, nullptr, why);
        }
        return;
    }
    if (f.next.valid())
        logf("[F%d] Random: the next draw, %s, is no longer in the pool (or hidden now): drawn again (%s)", fid,
             rand_name(fid, f.next.costume).c_str(), why);
    f.next = rand_draw(fid, why);
}
// What the save holds for Random outside the menu: its next draw when the network may hold that outfit, else nothing (the
// carrier: the alias wears it, or nobody knows its number)
rnd::Draw rand_save_draw(int fid) {
    auto it = g_rand.find(fid);
    if (it == g_rand.end()) return rnd::Draw{};
    const rnd::Draw& n = it->second.next;
    return rnd::save_holds(n, rand_local(fid, n), n.valid() && outfit_sendable(fid, n.costume));
}
// What the save holds outside the menu while `fid` has an intent: the carrier, or the game outfit Random drew (one the network
// may hold: anything else is worn on this PC only, rand_local)
int held_cos_of(int fid) {
    std::lock_guard lk(g_alias_mx);
    if (rand_intent(fid))
        if (const rnd::Draw d = rand_save_draw(fid); d.valid()) return d.costume;
    return save_cos_of(fid);
}
// The save entry of a character whose intent is Random: the game outfit drawn and its colour, else the carrier in a colour it
// has (one of ours drawn: the alias wears it). Its next draw is made first when there is none.
void rand_apply_save(int fid, Obj* e, const char* why) {
    std::lock_guard lk(g_alias_mx);
    rand_ensure_next(fid, why);
    if (const rnd::Draw d = rand_save_draw(fid); d.valid()) {
        set_cos(e, d.costume, fid, why);
        set_col(e, net_col_of(fid, d.costume, d.color), fid, why);   // a colour the network may not hold: worn on this PC (colour_only)
        return;
    }
    set_cos(e, save_cos_of(fid), fid, why);
    set_col(e, net_colour_of(fid, get_col(e)), fid, why);
}
// What the player's fighter of `fid` wears for Random in a battle: online the set's draw (once taken), elsewhere the next one
rnd::Draw rand_worn(int fid, bool net) {
    if (net) {
        auto s = g_rand_set.find(fid);
        return s != g_rand_set.end() && s->second.bound ? s->second.set : rnd::Draw{};
    }
    auto r = g_rand.find(fid);
    return r != g_rand.end() ? r->second.next : rnd::Draw{};
}

// ---- Battle Settings' Random colour (the Color Mod's Random value on Fighter Settings), under g_alias_mx ----
// Chosen when Battle Settings closes on it (rand_colour_close): next_colour holds its outfit and next colour from then on.
// Outside the menu the save holds that colour for a game outfit (a game colour: what the profile sends, the opponent sees it;
// an entry: its colour 02, the Color Mod dresses it here); a slot's save holds the carrier, the alias wears the colour.
const rnd::Draw* rand_colour_of(int fid) {
    auto r = g_rand.find(fid);
    return r != g_rand.end() && r->second.next_colour.valid() ? &r->second.next_colour : nullptr;
}
int intent_slot(int fid) {
    auto in = g_intent.find(fid);
    return in == g_intent.end() ? 0 : in->second.slot;
}
// Battle Settings closed: the menu showed `shown` with outfit `v`. Random (on colour 02, the Color Mod's Fighter Settings
// choice for that fighter and outfit, kept per fighter: colormod::fighter_random): its next colour kept (made now for a new
// outfit), the save holds it for a game outfit. Anything else: no Random colour for that fighter.
void rand_colour_close(int fid, Obj* e, int v, int shown) {
    const bool on = shown == rnd::kEntryCarrier && v >= 0 && !is_random(fid, v) && colormod::fighter_random(fid) == v;
    rnd::Fighter& f = g_rand[fid];
    if (!on) {
        if (!f.next_colour.valid()) return;
        f.next_colour = rnd::Draw{};
        g_rand_cset.erase(fid);
        g_rand_dirty = true;
        logf("[F%d] Random colour: no longer the choice", fid);
        return;
    }
    if (f.next_colour.costume != v) g_rand_cset.erase(fid);   // another outfit: the set (online) is taken again
    rand_ensure_next_colour(fid, v, "Random colour chosen: its next colour");
    if (!is_slot(fid, v) && !alias_game(fid, v))
        set_col(e, net_col_of(fid, v, rnd::worn_colour(f.next_colour.color)), fid, "Random colour: its next colour (what the network may hold)");
}
// Outside the menu: the save of a game outfit whose colour is Random holds its next colour (a profile built, a screen that
// lists outfits); a save that holds another outfit now is left as it is
void rand_colour_save(int fid, Obj* e, const char* why) {
    const rnd::Draw* n = rand_colour_of(fid);
    if (!n || intent_slot(fid) || get_cos(e) != n->costume) return;
    set_col(e, net_col_of(fid, n->costume, rnd::worn_colour(n->color)), fid, why);
}
// Battle Settings' Random colour of a slot the alias wears: online the set's (once taken), elsewhere the next one; -1 none
int rand_slot_colour(int fid, int slot, bool net) {
    const rnd::Draw* n = rand_colour_of(fid);
    if (!n || n->costume != slot) return -1;
    if (!net) return n->color;
    auto s = g_rand_cset.find(fid);
    return s != g_rand_cset.end() && s->second.costume == slot ? s->second.color : -1;
}

// Each pool as a log line when it changed since it was last logged (the game's outfits listed, the loader's the player sees now,
// each with the number of colours a draw of it takes). Under g_alias_mx.
void rand_log_pools(const char* why) {
    for (auto& [fid, rno] : g_random_no) {
        const std::vector<int> v = rand_outfits_of(fid);
        std::vector<int>& seen = g_rand_pool_seen[fid];
        if (seen == v) continue;
        seen = v;
        std::string line;
        for (int cos : v) {
            const std::vector<int> cs = rand_colours_of(fid, cos);
            line += (line.empty() ? "" : ", ") + rand_name(fid, cos) + " (" + (cs.empty() ? std::string("colours not known") : std::to_string(cs.size()) + " colours") + ")";
        }
        logf("[F%d] Random: the pool is %s (%s%s)", fid, line.c_str(), why, g_rand_game.count(fid) ? "" : "; the Costume row not read yet");
    }
}

// "Display NSFW Outfits" changed: a new round of every pool (the rows list other outfits now); a next draw, or a set's, hidden
// now is dropped (the next one is made at once, the alias stops wearing the set's at the next build of the fighters)
void rand_nsfw_changed() {
    std::lock_guard lk(g_alias_mx);
    for (auto& [fid, f] : g_rand) {
        rnd::refill(f);
        if (f.next.valid() && !rand_allowed(fid, f.next.costume)) f.next = rnd::Draw{};
        g_rand_dirty = true;
    }
    for (auto& [fid, f] : g_rand_replay) rnd::refill(f);
    for (auto& [fid, s] : g_rand_set)
        if (s.bound && !rand_allowed(fid, s.set.costume)) s.bound = false;
    rand_log_pools("Display NSFW Outfits changed");   // the loader's outfits come from the registry: shown or hidden at once
}

// Every game outfit's colours in the game's table, owned or not (Wael 22/11: no ownership limit; TableDataManager.
// GetFighterCostumeColors of its first record, as the replay tab's catalog reads them), once a session, on the game thread: the
// draws of an outfit the Costume row does not list (a replay forcing Outfit 3) have them too. Not read: tried again at the next
// screen that lists outfits.
void rand_read_colours(const char* why) {
    if (g_rand_colours_read || g_random_no.empty()) return;
    static bool told = false;
    if (g_game_rid.empty()) {
        if (!told) { told = true; logf("Random: the game's outfit colours not read yet (the costume table not read): Color 1 until then (%s)", why); }
        return;
    }
    auto* tm = api().get_managed_singleton("app.TableDataManager");
    Method* m_cols = tm ? method_of(tm->get_type_definition(), "GetFighterCostumeColors", 2) : nullptr;
    if (!m_cols) {
        if (!told) { told = true; logf("Random: TableDataManager.GetFighterCostumeColors not found: a game outfit draws among its Color row's colours (%s)", why); }
        return;
    }
    std::map<std::pair<int, int>, std::vector<int>> cols;
    size_t n = 0, empty = 0;
    for (auto& [key, rid] : g_game_rid) {
        Obj* list = call_obj(m_cols, tm, { arg_i32(rid), arg_bool(false) });
        std::vector<int>& cs = cols[key];
        for (int j = 0, k = list_count(list); j < k; ++j) {
            int32_t no = -1;
            if (Obj* cr = list_item(list, j); cr && get_i32(cr, "colorNo", no) && no >= 0 && no < rnd::kEntryMin
                && std::find(cs.begin(), cs.end(), no) == cs.end())
                cs.push_back(no);
        }
        n += cs.size();
        empty += cs.empty() ? 1 : 0;
    }
    std::lock_guard lk(g_alias_mx);
    g_rand_colours = std::move(cols);
    g_rand_colours_read = true;
    logf("Random: every game outfit's colours read from the game's table, owned or not (%zu outfits, %zu colours, %zu with none; %s)",
         g_rand_colours.size(), n, empty, why);
}

// The game's outfits each character's Costume row lists, on the game thread offline (the screens that list outfits). Online the
// game answers with what the account owns (REFramework stops Lua scripts then, an unlock-all script's hooks with them): the pools
// keep the outfits read last offline, the loader's come from the registry at each draw (rand_outfits_of). A number neither one of
// the loader's nor in the game's costume table is never taken (rnd::split_listed).
void rand_read_lists(const char* why) {
    if (g_random_no.empty()) return;
    rand_read_colours(why);
    static bool told_online = false, told_missing = false;
    if (online_now()) {
        if (!told_online) {
            told_online = true;
            std::lock_guard lk(g_alias_mx);
            logf("Random: the Costume rows are not read during or after an online battle until the next offline one: the game's outfits "
                 "read last stay, the loader's follow the registry (%s)", why);
            rand_log_pools(why);
        }
        return;
    }
    told_online = false;
    Obj* ci = costume_inventory();
    static Method* m_list = nullptr;
    if (ci && !m_list) m_list = method_of(ci->get_type_definition(), "GetCostumeNoList", 1);
    if (!ci || !m_list) {
        if (!told_missing) {
            told_missing = true;
            logf("Random: the Costume rows cannot be read (%s): the pools hold Outfit 1 and the loader's outfits (%s)",
                 ci ? "CostumeInventory.GetCostumeNoList not found" : "no costume inventory yet", why);
        }
        return;
    }
    std::map<int, rnd::Listed> got;
    int failed = 0, empty = 0;
    for (auto& [fid, rno] : g_random_no) {
        bool ok = false;
        const std::vector<uint32_t> listed = listed_outfits(m_list, ci, fid, &ok);
        if (!ok) { ++failed; continue; }
        std::vector<int> v;
        for (uint32_t c : listed) v.push_back(static_cast<int>(c));
        // At the game's start the rows are empty until the login, or without what was bought (ownership.hpp): taken as an answer, a
        // game outfit kept as the next draw was "no longer in the pool" and drawn again at each launch (a list played in order lost
        // its place)
        if (!g_after_title || !rnd::list_answers(v)) { ++empty; continue; }
        const int f = fid;
        got[fid] = rnd::split_listed(v, rno, [f](int c) { return is_slot(f, c); },
                                     g_table_ok ? std::function<bool(int)>([f](int c) { return in_table(f, c); }) : nullptr);
    }
    if (failed) logf("Random: %d Costume row%s could not be read: their pools keep what was read before (%s)", failed, failed == 1 ? "" : "s", why);
    static bool told_early = false;         // (before the login: once, the start asks several times)
    if (empty && (g_after_title || !std::exchange(told_early, true)))
        logf("Random: %d Costume row%s not taken as they are (%s): their pools and next draws keep what they had (%s)", empty, empty == 1 ? "" : "s",
             g_after_title ? "without Outfit 1: the inventory is not loaded yet" : "before the login", why);
    std::lock_guard lk(g_alias_mx);
    for (auto& [fid, l] : got) {
        std::vector<int>& seen = g_rand_unknown_seen[fid];
        if (!l.unknown.empty() && seen != l.unknown) {
            std::string nos;
            for (int c : l.unknown) nos += (nos.empty() ? "" : ", ") + std::to_string(c);
            logf("[F%d] Random: costume %s listed by the game but neither one of the loader's outfits (registry.json) nor in the game's "
                 "costume table (a pak another program left?): never drawn (%s)", fid, nos.c_str(), why);
        }
        seen = l.unknown;
        g_rand_game[fid] = std::move(l.game);
    }
    rand_log_pools(why);
}

// The rounds and next draws state.json kept: the numbers neither one of the loader's outfits nor in the game's costume table
// dropped (a session that had a pak another program left drew them: 22/11, Ryu's next draw "costume 17"). Once, when the table is
// known.
void rand_forget_unknown() {
    std::lock_guard lk(g_alias_mx);
    int n = 0;
    for (auto* all : { &g_rand, &g_rand_replay })
        for (auto& [fid, f] : *all) {
            const int f_id = fid;
            const int k = rnd::forget(f, [f_id](int c) { return !unknown_outfit(f_id, c); });
            if (!k) continue;
            n += k;
            logf("[F%d] Random: %d value%s kept in state.json (%s) for outfits neither the loader's nor in the game's costume table: dropped",
                 fid, k, k == 1 ? "" : "s", all == &g_rand ? "rounds, next draws" : "Replays' rounds");
        }
    if (n) g_rand_dirty = true;
}

// The network decision of a fighter in the log, one line each time it changes (Wael 24/11/2026): where it was made, what the save
// (or the description) held, what this PC wears, what the network gets, why. Under g_alias_mx.
std::map<int, std::string> g_pick_seen;
std::string pick_text(int fid, int cos, int col) {
    char c[24];
    snprintf(c, sizeof c, " colour %d", col);
    if (is_random(fid, cos)) return "Random" + std::string(c);
    return (is_mod_slot(fid, cos) ? "slot " : "") + rand_name(fid, cos) + c;
}
void log_pick(int fid, const char* where, int save_cos, int save_col, const carrier::Pick& p) {
    const std::string worn = pick_text(fid, p.worn_cos, p.worn_col), net = pick_text(fid, p.net_cos, p.net_col);
    const std::string sig = worn + "|" + net + "|" + p.why;
    std::string& seen = g_pick_seen[fid];
    if (seen == sig) return;
    seen = sig;
    logf("[F%d] online pick (%s): the save held %s; worn on this PC: %s; the network gets %s (%s)", fid, where,
         pick_text(fid, save_cos, save_col).c_str(), worn.c_str(), net.c_str(), p.why);
}

// Battle Settings opened: the menu shows the slot where the save has the carrier (a hidden slot is not
// in its list: the menu shows the carrier), Random where the save has what Random drew
void on_menu_open() {
    logf("costumes: Battle Settings opened");
    for (auto& [fid, e] : save_entries()) {
        auto& in = g_intent[fid];
        // a game outfit whose colour is Random: colour 02 back in the save, the Color Mod's Random value rides on it (its
        // Fighter Settings walk to Random starts there)
        if (const rnd::Draw* n = rand_colour_of(fid); n && !in.slot && get_cos(e) == n->costume && get_col(e) != rnd::kEntryCarrier)
            set_col(e, rnd::kEntryCarrier, fid, "so the menu shows Random");
        if (!in.slot) {   // an outfit the network holds in a colour it may not hold: the save held Color 1 outside the menu
            const int v = get_cos(e);
            if (in.color >= 0 && !rand_colour_of(fid) && outfit_sendable(fid, v) && !colour_sendable(fid, v, in.color)
                && get_col(e) == net_col_of(fid, v, in.color))
                set_col(e, in.color, fid, "so the menu shows the colour");
            continue;
        }
        if (!wearable(fid, in.slot)) {
            // a game outfit kept as the intent that the network may hold now (the account's: bought, or its ownership read since):
            // the menu shows it, its close decides again. A hidden slot: the menu shows the carrier, as before.
            if (!is_slot(fid, in.slot) && !unknown_outfit(fid, in.slot) && outfit_sendable(fid, in.slot) && get_cos(e) == held_cos_of(fid)) {
                set_cos(e, in.slot, fid, "so the menu shows the outfit (the account's now)");
                if (in.color >= 0) set_col(e, in.color, fid, "so the menu shows the colour");
            }
            continue;
        }
        // Random: the save first gets what it must hold for the next draw now (an online set drew a new one since the save was
        // last written, with no fighter profile in between: the save still held the last draw's outfit, DriveTech for one, and
        // the menu showed it in place of Random, which its close then took as the choice)
        if (is_random(fid, in.slot) && get_cos(e) != in.slot) rand_apply_save(fid, e, "Battle Settings opened: Random's next draw");
        if (get_cos(e) == held_cos_of(fid)) set_cos(e, in.slot, fid, is_random(fid, in.slot) ? "so the menu shows Random" : "so the menu shows the slot");
        else if (get_cos(e) != in.slot)
            logf("[F%d] Battle Settings opened: the save holds outfit %d, not %d: the menu shows it (the choice stays %d until the menu "
                 "closes)", fid, get_cos(e), held_cos_of(fid), in.slot);
        // Random's Color row has one value (insert_colors)
        const int col = is_random(fid, in.slot) ? 0 : in.color;
        if (col >= 0 && get_col(e) != col) set_col(e, col, fid, "so the menu shows the colour");
    }
}

// What Battle Settings would show for `fid` while the save holds outfit `cos` in colour `col`: on_menu_open's rules, nothing
// written (vrival_logic.hpp: V-Rival's popup starts on it). Under g_alias_mx.
carrier::Choice settings_shows(int fid, int cos, int col) {
    vrival::Shown s;
    s.save = { cos, col };
    const auto in = g_intent.find(fid);
    if (in == g_intent.end()) return s.save;
    s.slot = in->second.slot;
    s.colour = in->second.color;
    const rnd::Draw* n = rand_colour_of(fid);
    if (!s.slot) {
        s.colour_kept = s.colour >= 0 && !n && outfit_sendable(fid, cos) && !colour_sendable(fid, cos, s.colour)
                        && col == net_col_of(fid, cos, s.colour);
        return vrival::shown_choice(s);
    }
    s.random = is_random(fid, s.slot);
    s.held = held_cos_of(fid);
    // (a game outfit kept beside the save that the account owns since: the menu shows it too)
    s.worn = wearable(fid, s.slot) || (!is_slot(fid, s.slot) && !unknown_outfit(fid, s.slot) && outfit_sendable(fid, s.slot));
    if (n && n->costume == s.slot) s.random_colour = rnd::worn_colour(n->color);
    return vrival::shown_choice(s);
}

// Battle Settings closed: what the menu shows is the player's real choice; the save gets what the network may hold (pick_for:
// a slot, an outfit or a colour the account does not really own is the carrier / Color 1, Wael 24/11/2026), the intent what this
// PC wears over it
void on_menu_close() {
    logf("costumes: Battle Settings closed");
    bool chosen_over_gone = false;
    for (auto& [fid, e] : save_entries()) {
        int v = get_cos(e);
        // another outfit chosen where the one chosen before is gone: state.json is written, or the next start would take the game
        // outfit that stood for the old one ("Outfit Others See") for its stand-in again and undo the choice
        if (v != carrier::kOutfit1 && g_gone_done.count(fid)) chosen_over_gone = true;
        const int col_shown = get_col(e);
        // The menu showed the carrier in place of a hidden slot: left so, the choice is kept for the
        // day the outfit is the player's again (until then the alias leaves it out)
        if (v == save_cos_of(fid) && g_intent[fid].slot && is_slot(fid, g_intent[fid].slot) && !shown(fid, g_intent[fid].slot)) continue;
        rand_colour_close(fid, e, v, col_shown);       // a Random colour (before the slot's save gets its carrier colour)
        if (is_random(fid, v)) {
            if (v != g_intent[fid].slot) g_rand_set.erase(fid);   // another choice: Random's set (online) is taken again
            set_intent_slot(fid, v, "chosen in the menu");
            set_intent_color(fid, get_col(e), "chosen in the menu");
            rand_apply_save(fid, e, "Random chosen: its next draw");
            continue;
        }
        // a number neither one of the loader's outfits nor in the game's costume table (a pak another program left): never held by
        // the save, never sent as it is; the carrier in Color 1 in its place, no choice kept (pick_for: not known)
        if (unknown_outfit(fid, v))
            logf("[F%d] Battle Settings: outfit %d is neither one of the loader's nor in the game's costume table: %s in its place",
                 fid, v, carrier_name(fid).c_str());
        const int c = get_col(e);   // (a Random colour of a game outfit: its next one, rand_colour_close)
        const carrier::Pick p = pick_for(fid, v, c);
        const carrier::Kept k = carrier::intent_of(p);
        if (k.slot != g_intent[fid].slot) g_rand_set.erase(fid);   // another choice: Random's set (online) is taken again
        set_intent_slot(fid, k.slot, "chosen in the menu");
        set_cos(e, p.net_cos, fid, "what the game and the network must see");
        log_pick(fid, "Battle Settings closed", v, c, p);
        // a Random colour of an outfit the network holds as it is: the save keeps its next colour (rand_colour_close)
        if (!k.slot && rand_colour_of(fid)) continue;
        set_intent_color(fid, k.color, k.slot ? "chosen in the menu" : k.color >= 0 ? "chosen in the menu (worn on this PC only)"
                                                                                   : "a colour the network may hold chosen");
        set_col(e, p.net_col, fid, "what the network must see");
    }
    if (chosen_over_gone) { g_gone_done.clear(); save_state(); }
}

// "Display NSFW Outfits" off: a choice of an NSFW outfit (Battle Settings' choice kept as the intent, the save holding
// its carrier or its number) goes back to the character's Outfit 1, in the colour chosen with it when Outfit 1 has it.
// A character whose save entry cannot be reached yet keeps its choice until it can (the hidden outfit is never worn:
// the alias leaves hidden slots out).
void drop_nsfw_choices(const std::map<int, Obj*>& entries) {
    if (!g_nsfw_slots || g_show_nsfw) return;
    for (auto& [fid, in] : g_intent) {
        if (!in.slot || !nsfw_hidden(fid, in.slot)) continue;
        auto it = entries.find(fid);
        if (it == entries.end()) continue;
        Obj* e = it->second;
        const int was = in.slot, colour = in.color;
        const char* why = "NSFW outfit hidden (Display NSFW Outfits off): Outfit 1";
        logf("[F%d] slot v%02d is an NSFW outfit and NSFW outfits are hidden: the choice goes back to Outfit 1", fid, was);
        set_intent_slot(fid, 0, why);
        const int v = get_cos(e);
        if (v == save_cos_of(fid) || v == was) set_cos(e, carrier::kOutfit1, fid, why);
        const int c = ownership::outfit1_colour(colour, get_col(e), g_f[fid].o1_colors);
        // through the decision (Wael 24/11/2026): a colour the account does not really own is worn on this PC over Color 1
        const int cos = get_cos(e), col = c >= 0 ? c : get_col(e);
        const carrier::Pick p = pick_for(fid, cos, col);
        const carrier::Kept k = carrier::intent_of(p);
        set_intent_slot(fid, k.slot, why);
        set_intent_color(fid, k.color, why);
        set_cos(e, p.net_cos, fid, why);
        set_col(e, p.net_col, fid, why);
        log_pick(fid, "an NSFW outfit hidden", cos, col, p);
    }
}

// Outside the menu the save holds only what the network may hold (pick_for), never a former carrier (Wael 24/11/2026: "quoi
// qu'il arrive"): a slot number, an outfit or a colour the account does not really own found there (a choice the plugin did not
// see: a menu close missed, a path of the game's own, a save of an older version) becomes the intent (carrier::real_choice) and
// the save gets the decision. Run at boot, when Battle Settings closes, at the select screens, at every fighter profile the game
// builds or sends, and after a battle was set up from a save that held such a value (g_save_check).
void safety_net() {
    std::lock_guard lk(g_alias_mx);   // the intents and Random's draws, which the hooks read
    bool carriers_saved = false;
    const auto entries = save_entries();
    for (auto& [fid, e] : entries) {
        int v = get_cos(e);
        auto& fr = g_f[fid];
        auto& in = g_intent[fid];
        // The mod of the outfit chosen here is gone (load_state): the save holds the game outfit the plugin had put there for it
        // ("Outfit Others See"), not a choice of the player's. Back to Outfit 1, once.
        const bool gone = g_gone.erase(fid) != 0;
        if (gone) g_gone_done.insert(fid);
        if (gone && !in.slot && v != carrier::kOutfit1 && v == saved_carrier_of(fid)) {
            logf("[F%d] the outfit chosen is no longer installed: %s, which stood for it, goes back to Outfit 1", fid, ownership::outfit_label(v).c_str());
            set_cos(e, carrier::kOutfit1, fid, "the outfit chosen is gone");
            v = carrier::kOutfit1;
        }
        // A retouch's former outfit chosen in Battle Settings: the game outfit it is an option of now, in the
        // colour chosen when the carrier has it (load_state, rto::migrate_former)
        if (auto tg = g_to_game.find(fid); tg != g_to_game.end()) {
            const ToGame t = tg->second;
            g_to_game.erase(tg);
            const std::string why = ownership::outfit_label(t.costume) + ": outfit " + std::to_string(t.from)
                                  + " was a retouch, now an option of it";
            set_cos(e, t.costume, fid, why.c_str());
            if (t.color >= 0 && (!fr.base_known || fr.base_colors.count(t.color))) set_col(e, t.color, fid, why.c_str());
            v = get_cos(e);
            carriers_saved = true;   // state.json: the former slot goes
        }
        // The carrier changed since the save was given one (a DriveTech added by a game update, or
        // DriveTech written for a character that has none by 1.11.1 and before): the save gets the
        // carrier, in the colour the menu would have given it
        if (g_table_ok) {
            const int was = saved_carrier_of(fid);
            if (carrier::stale(was, fr.carrier, v, in.slot != 0, fr.costumes.count(v) != 0)) {
                std::string why = "carrier changed: " + ownership::outfit_label(was) + " -> " + carrier_name(fid);
                set_cos(e, fr.carrier, fid, why.c_str());
                v = fr.carrier;
                if (fr.base_known) {
                    int c = in.color >= 0 ? in.color : get_col(e);
                    if (!fr.base_colors.count(c)) c = fr.base_min;
                    set_col(e, c, fid, why.c_str());
                }
            }
            if (fr.carrier >= 0 && was != fr.carrier) { g_saved_carrier[fid] = fr.carrier; carriers_saved = true; }
        }
        // Random: the save holds its next draw (an outfit and a colour the network may hold) or the carrier
        if (rand_intent(fid)) { rand_apply_save(fid, e, "Random: its next draw"); continue; }
        const int c = get_col(e);
        const bool outfit_ok = outfit_sendable(fid, v), colour_ok = outfit_ok && colour_sendable(fid, v, c);
        // Battle Settings' Random colour of the outfit the save holds as it is: its next colour (over whatever colour is there)
        if (const rnd::Draw* n = rand_colour_of(fid); n && outfit_ok && !in.slot && n->costume == v) {
            rand_colour_save(fid, e, "Random colour: its next colour");
            continue;
        }
        if (unknown_outfit(fid, v))
            logf("[F%d] the save holds outfit %d, neither one of the loader's nor in the game's costume table: %s in its place", fid, v,
                 carrier_name(fid).c_str());
        // (a Random colour of another outfit: the intent's colour is the one chosen before it, kept for that outfit, not this one's)
        const bool rcol = rand_colour_of(fid) != nullptr;
        const carrier::Choice ch = carrier::real_choice(v, c, in.slot, rcol && !in.slot ? -1 : in.color, outfit_ok, colour_ok);
        const carrier::Pick p = pick_for(fid, ch.costume, ch.colour);
        const carrier::Kept k = carrier::intent_of(p);
        const char* why = !outfit_ok ? (is_slot(fid, v) ? "slot found in the save outside the menu"
                                                         : "outfit found in the save outside the menu (the network may not hold it)")
                        : !colour_ok ? "colour found in the save outside the menu (the network may not hold it)"
                                     : "safety net";
        set_intent_slot(fid, k.slot, why);
        if (k.slot || !rcol || k.color >= 0) set_intent_color(fid, k.color, why);
        set_cos(e, p.net_cos, fid, "safety net: what the network may hold");
        set_col(e, p.net_col, fid, "safety net: what the network may hold");
        log_pick(fid, "safety net", v, c, p);
        // the Random outfit's own number found in the save: Random is the intent, the save gets its next draw
        if (is_random(fid, k.slot)) rand_apply_save(fid, e, "Random: its next draw");
    }
    if (carriers_saved) save_state();
    drop_nsfw_choices(entries);
}

// ---------------------------------------------------------------------------------------------
// Ownership
// ---------------------------------------------------------------------------------------------

constexpr int kStaticMin = 5000, kStaticMax = 8199;    // the loader's static records
constexpr int kColorMin = 6000, kColorMax = 12999;     // colour ids ever used (slots: 9000+)

Obj* costume_inventory() {
    auto* im = api().get_managed_singleton("app.InventoryManager");
    return im ? get_obj(im, "_Costume") : nullptr;
}

// The description of the battle being loaded or played (bFlowManager -> flow map -> m_desc), if any
Obj* battle_desc() {
    auto* fm = api().get_managed_singleton("app.bFlowManager");
    auto* fw = fm ? get_obj(fm, "m_flow_work") : nullptr;
    auto* map = fw ? get_obj(fw, "_FlowMap") : nullptr;
    auto* desc = map ? get_obj(map, "m_desc") : nullptr;
    return alive(desc) ? desc : nullptr;
}

// An online battle is loaded or played. REFramework stops Lua scripts then, the hooks of an
// unlock-all script with them, so the game answers with what the player really owns: ownership is
// not asked then. (The description of the last battle stays after it: until the next offline
// battle, the answers already given are kept.)
bool online_now() {
    bool net = false;
    auto* desc = battle_desc();
    return desc && get_bool(desc, "IsNetwork", net) && net;
}

// ---- ownership probe: read-only, off by default ----
// With reframework/data/SF6_CostumeSlots_data/ownership_probe.txt present, each ownership pass
// (boot, title screen left, character select, Battle Settings) logs what the game's candidate
// methods answer for the outfits of the characters that have slots, 8 times a session at most:
// the list of the select screen (CostumeInventory.GetCostumeNoList), Contains(chara, no), and per
// record ExistsSaveData (bought), IsDefaultItem, IsValidItem and DlcManager.IsValidDlcItem.
const char* kProbe = "reframework/data/SF6_CostumeSlots_data/ownership_probe.txt";
int g_probe_left = -1;              // -1: switch file not looked for yet
bool g_probe_boot = false;          // one pass logged before the title screen (boot passes repeat)

std::vector<uint32_t> listed_outfits(Method* m_list, Obj* ci, int fid, bool* ok) {
    std::vector<uint32_t> out;
    auto r = call(m_list, ci, { arg_i32(fid) });
    *ok = !r.exception_thrown && r.ptr;
    if (!*ok) return out;
    auto* lst = reinterpret_cast<Obj*>(r.ptr);
    int n = list_count(lst);
    for (int i = 0; i < n; ++i)
        if (auto el = list_elem(lst, i); el.ok && el.vt) out.push_back(el.ret.dword);
    return out;
}

void probe(Obj* ci, const char* why) {
    if (g_probe_left < 0) g_probe_left = GetFileAttributesA(kProbe) != INVALID_FILE_ATTRIBUTES ? 8 : 0;
    if (g_probe_left == 0 || (!g_after_title && g_probe_boot)) return;
    g_probe_boot = true;
    --g_probe_left;
    TD* td = ci->get_type_definition();
    Method* m_rec = method_of(td, "GetMasterDataRecord", 1);
    Method* m_list = method_of(td, "GetCostumeNoList", 1);
    Method* m_has = method_of(td, "Contains", 2);
    auto* dlc = api().get_managed_singleton("app.DlcManager");
    Method* m_dlc = dlc ? method_of(dlc->get_type_definition(), "IsValidDlcItem", 2) : nullptr;
    bool av_ok = false;
    bool av = call_bool(ci, "get_Available", {}, &av_ok);
    auto cat = call(ci, "get_Category");
    int category = cat.exception_thrown ? -1 : static_cast<int>(cat.dword);
    logf("probe (%s): online %d, inventory available %s, DlcManager %s, costume category %d, methods list %d contains %d record %d dlc %d",
         why, online_now() ? 1 : 0, av_ok ? (av ? "1" : "0") : "?", dlc ? "found" : "missing", category,
         m_list ? 1 : 0, m_has ? 1 : 0, m_rec ? 1 : 0, m_dlc ? 1 : 0);
    if (!m_rec) return;
    std::map<int, std::map<int, int>> recs;          // fighter -> costume -> vanilla record id (the loader's are 5000+)
    for (int rid = 1; rid < 1000; ++rid) {
        int32_t fid = 0, cn = -1;
        auto* rec = call_obj(m_rec, ci, { arg_i32(rid) });
        if (rec && get_i32(rec, "fighterId", fid) && get_i32(rec, "costumeNo", cn) && g_slot_of.count(fid) && cn >= 0)
            recs[fid][cn] = rid;
    }
    auto yn = [](bool ok, bool v) { return ok ? (v ? "1" : "0") : "?"; };
    for (int fid : g_fighters) {
        std::string line = "probe F" + std::to_string(fid) + " list=[";
        bool lok = false;
        auto listed = m_list ? listed_outfits(m_list, ci, fid, &lok) : std::vector<uint32_t>{};
        for (size_t i = 0; i < listed.size(); ++i) line += (i ? "," : "") + std::to_string(listed[i]);
        line += lok ? "]" : "?]";
        for (auto& [cn, rid] : recs[fid]) {
            bool k1 = false, k2 = false, k3 = false, k4 = false, k5 = false;
            bool has = false;
            if (m_has) { auto r = call(m_has, ci, { arg_i32(fid), arg_i32(cn) }); k1 = !r.exception_thrown; has = k1 && r.byte != 0; }
            bool save = call_bool(ci, "ExistsSaveData", { arg_i32(rid) }, &k2);
            bool def = call_bool(ci, "IsDefaultItem", { arg_i32(rid) }, &k3);
            bool valid = call_bool(ci, "IsValidItem", { arg_i32(rid) }, &k4);
            bool dv = false;
            if (m_dlc && category >= 0) { auto r = call(m_dlc, dlc, { arg_i32(category), arg_i32(rid) }); k5 = !r.exception_thrown; dv = k5 && r.byte != 0; }
            char b[128];
            snprintf(b, sizeof b, " | c%d r%d: has %s save %s default %s valid %s dlc %s", cn, rid,
                     yn(k1, has), yn(k2, save), yn(k3, def), yn(k4, valid), yn(k5, dv));
            line += b;
        }
        logf("%s", line.c_str());
    }
}

// Manager mode only (ownership.hpp): the game's answer for the outfits the slots are made from: the
// costume numbers it lists for each character (CostumeInventory.GetCostumeNoList). Asked offline
// only, for the outfits not known to be owned yet; a slot whose outfit the game does not list once
// the title screen is left (purchases and DLC known) is hidden, with one log line. Normal mode: nothing
// is asked, every slot is shown.
bool g_check_off = false;
bool g_online_logged = false;

void check_outfits(Obj* ci, const char* why) {
    if (g_check_off) return;
    if (!g_book.check()) {
        g_check_off = true;
        logf("costumes: every slot shown and owned, whatever outfit it is made from (the online alias keeps it on this PC)");
        return;
    }
    static bool told_rule = false;
    if (!told_rule) {
        told_rule = true;
        logf("costumes: a slot is shown only while the game lists the outfit it is made from as the player's (%s)",
             g_managed ? "Manager mode, the Manager's rules" : "normal mode, ownership.hpp kLimitToOwnedOutfits");
    }
    if (online_now()) {
        if (!g_online_logged) { logf("costumes: online battle, outfit ownership not asked (the answers already given are kept)"); g_online_logged = true; }
        return;
    }
    g_online_logged = false;
    probe(ci, why);
    static Method* m_list = nullptr;
    if (!m_list) m_list = method_of(ci->get_type_definition(), "GetCostumeNoList", 1);
    if (!m_list) {
        g_check_off = true;
        logf("costumes: CostumeInventory.GetCostumeNoList not found, every slot shown whatever outfit it is made from");
        return;
    }
    for (int fid : g_fighters) {
        bool ask = false;
        for (auto& [cos, idx] : g_slot_of[fid]) ask |= g_book.open(fid, g_slots[idx].base);
        if (!ask) continue;
        bool ok = false;
        auto listed = listed_outfits(m_list, ci, fid, &ok);
        if (!ok) continue;
        for (auto& [cos, idx] : g_slot_of[fid]) g_book.answer(fid, g_slots[idx].base, listed, g_after_title);
    }
    for (auto& s : g_slots) {
        bool hidden = !g_book.shown(s.fighter, s.base);
        if (hidden == s.told_hidden) continue;
        s.told_hidden = hidden;
        std::string outfit = ownership::outfit_label(s.base);
        const char* mod = s.label.empty() ? "?" : s.label.c_str();
        if (hidden) logf("[F%d] slot v%02d (%s, %s) hidden: made for %s, which the player does not own", s.fighter, s.costume_no, s.name.c_str(), mod, outfit.c_str());
        else logf("[F%d] slot v%02d (%s, %s) shown: the player owns %s now", s.fighter, s.costume_no, s.name.c_str(), mod, outfit.c_str());
    }
}

// true when the save answered (it is loaded)
bool give_ownership(const char* why) {
    auto* ci = costume_inventory();
    if (!ci || g_slots.empty()) return false;
    check_outfits(ci, why);
    int added = 0, taken = 0; bool any = false;
    for (auto& s : g_slots) {
        bool ok = false;
        bool has = call_bool(ci, "ExistsSaveData", { arg_i32(s.record_id) }, &ok);
        if (!ok) continue;
        any = true;
        bool show = visible(s);   // the player's outfit, and not an NSFW outfit while those are hidden
        if (show && !has) {
            call(ci, "AddDlcSaveData", { arg_i32(s.record_id) });
            if (wjournal::on()) wjournal::log("OWN_ADD obj=%p AddDlcSaveData record=%d", (void*)ci, s.record_id);
            ++added;
        } else if (!show && has) {
            // owned in an earlier session, or before the game answered
            call(ci, "DeleteDlcSaveData", { arg_i32(s.record_id) });
            if (wjournal::on()) wjournal::log("OWN_DEL obj=%p DeleteDlcSaveData record=%d (hidden)", (void*)ci, s.record_id);
            ++taken;
        }
    }
    if (taken) logf("costumes: ownership taken back from %d hidden slots", taken);
    if (added || !g_owned_once) logf("costumes: ownership given to %d of %zu slots", added, g_slots.size());
    if (any && !g_owned_once) { g_owned_once = true; if (g_revoke_cursor == -1) g_revoke_cursor = kStaticMin; }
    return any;
}

// A static record owned but not in the registry: a slot whose mod was removed. DLC ownership is
// kept in the save, so it is taken back (a slice of ids per frame).
void revoke_slice() {
    if (g_revoke_cursor < kStaticMin) return;
    auto* ci = costume_inventory();
    if (!ci) return;
    static std::unordered_set<int> wanted;
    if (wanted.empty()) for (auto& s : g_slots) wanted.insert(s.record_id);
    int stop = std::min(g_revoke_cursor + 199, kStaticMax), revoked = 0;
    for (int id = g_revoke_cursor; id <= stop; ++id) {
        if (wanted.count(id)) continue;
        bool ok = false;
        if (call_bool(ci, "ExistsSaveData", { arg_i32(id) }, &ok) && ok) {
            call(ci, "DeleteDlcSaveData", { arg_i32(id) });
            if (wjournal::on()) wjournal::log("OWN_DEL obj=%p DeleteDlcSaveData record=%d", (void*)ci, id);
            ++revoked;
        }
    }
    if (revoked) logf("costumes: %d stale slot ownerships taken back", revoked);
    g_revoke_cursor = stop >= kStaticMax ? -2 : stop + 1;
}

// A colour owned but without a record: slots removed, old ids. Taken back, a slice per frame.
void color_cleanup_slice() {
    if (g_color_cursor < kColorMin || !g_color_dict || !alive(g_color_dict)) return;
    auto* im = api().get_managed_singleton("app.InventoryManager");
    auto* ci = im ? get_obj(im, "_Color") : nullptr;
    if (!ci) return;
    if (g_color_delete.empty()) {
        for (const char* n : { "DeleteSaveData", "RemoveSaveData", "DeleteDlcSaveData" })
            if (method_of(ci->get_type_definition(), n, 1)) { g_color_delete = n; break; }
        if (g_color_delete.empty()) { g_color_cursor = -2; return; }
    }
    int stop = std::min(g_color_cursor + 249, kColorMax), revoked = 0;
    for (int id = g_color_cursor; id <= stop; ++id) {
        bool ok1 = false, ok2 = false;
        bool has_rec = call_bool(g_color_dict, "ContainsKey", { arg_i32(id) }, &ok1);
        bool owned = call_bool(ci, "ExistsSaveData", { arg_i32(id) }, &ok2);
        if (ok1 && ok2 && owned && !has_rec) {
            call(ci, g_color_delete.c_str(), { arg_i32(id) });
            if (wjournal::on()) wjournal::log("COL_DEL obj=%p %s id=%d", (void*)ci, g_color_delete.c_str(), id);
            ++revoked;
        }
    }
    if (revoked) logf("costumes: %d orphan colour ownerships taken back", revoked);
    g_color_cursor = stop >= kColorMax ? -2 : stop + 1;
}

// ---------------------------------------------------------------------------------------------
// Boot: each character's carrier and its colours, the slots' colour records, their select screen data
// ---------------------------------------------------------------------------------------------

// Boot passes without an answer from the costume table before the carriers are taken from the
// scene's folders instead (30 s; the table answered at the first pass so far)
constexpr int kTablePasses = 60;
int g_table_passes = 0;

// The carriers from the folders the scene has (fighterNNN/esfNNNv00 to ...v04), one walk: only when the costume
// table gives no answer (a game update). false while the scene has no folder.
bool carriers_from_folders() {
    if (!cache_folder_methods()) return false;
    auto* sc = current_scene();
    auto* root = sc ? call_obj(m_first_folder, sc) : nullptr;
    if (!root) return false;
    std::map<std::string, std::pair<int, int>> want;   // folder suffix -> fighter, costume
    for (int fid : g_fighters)
        for (int c = carrier::kOutfit1; c <= carrier::kDriveTech; ++c) {
            char b[64]; snprintf(b, sizeof b, "fighter%03d/esf%03dv%02d", fid, fid, c);
            want[b] = { fid, c };
        }
    std::map<int, std::set<int>> has;
    walk_folders(root, 0, [&](Obj* f) {
        std::string p = fld_path(f);
        for (auto& [sfx, fc] : want) if (ends_with(p, sfx)) { has[fc.first].insert(fc.second); break; }
        return true;
    });
    for (int fid : g_fighters) { g_f[fid].costumes = has[fid]; set_carrier(fid); }
    logf("costumes: the game's costume table gives no answer, carriers taken from the scene's folders");
    return true;
}

// The carriers once (carrier.hpp), from the game's costume table: CostumeInventory.GetMasterDataRecord,
// records 1.. (the loader's start at 5000) with fighterId and costumeNo, read until 100 ids in a row
// have none (the game's ids run 1-148 on 13/10, no gap). Then the carrier's colours
// (TableDataManager.GetFighterCostumeColors of its record), until every character's are known.
void read_carriers() {
    if (g_bc_done) return;
    auto* tm = api().get_managed_singleton("app.TableDataManager");
    auto* ci = costume_inventory();
    Method* m_rec = ci ? method_of(ci->get_type_definition(), "GetMasterDataRecord", 1) : nullptr;
    Method* m_cols = tm ? method_of(tm->get_type_definition(), "GetFighterCostumeColors", 2) : nullptr;
    std::map<int, std::map<int, int>> rid_of;        // fighter -> costume -> record id
    int hits = 0;
    if (m_rec)
        for (int rid = 1, last = 0; rid < kStaticMin && rid - last <= 100; ++rid) {
            auto* rec = call_obj(m_rec, ci, { arg_i32(rid) });
            int32_t fid = 0, cn = -1;
            if (!rec || !get_i32(rec, "fighterId", fid) || !get_i32(rec, "costumeNo", cn)) continue;
            last = rid; ++hits;
            if (g_slot_of.count(fid) && cn >= 0) rid_of[fid].emplace(cn, rid);   // the first record of an outfit
        }
    for (auto& [fid, by] : rid_of)
        for (auto& [cn, rid] : by) g_game_rid[{ fid, cn }] = rid;     // Random's colours (rand_read_lists)
    if (!g_carriers_done) {
        const char* src = "the game's costume table";
        if (hits) {
            g_table_ok = true;
            for (int fid : g_fighters) {
                auto& fr = g_f[fid];
                for (auto& [cn, rid] : rid_of[fid]) fr.costumes.insert(cn);
                set_carrier(fid);
            }
        } else if (++g_table_passes < kTablePasses || !carriers_from_folders()) return;
        else src = "the scene's folders";
        for (int fid : g_fighters) {
            auto& fr = g_f[fid];
            if (fr.carrier < 0) {
                fr.left_out = true;
                logf("[F%d] neither Outfit 1 nor DriveTech in %s: left out of the alias", fid, src);
            }
        }
        g_carriers_done = true;
    }
    if (!m_cols) return;
    if (g_nsfw_slots)   // Outfit 1's colours: where a hidden NSFW outfit's choice goes back (drop_nsfw_choices)
        for (int fid : g_fighters) {
            auto& fr = g_f[fid];
            auto r = rid_of[fid].find(carrier::kOutfit1);
            if (!fr.o1_colors.empty() || r == rid_of[fid].end()) continue;
            if (auto* cls = call_obj(m_cols, tm, { arg_i32(r->second), arg_bool(false) })) {
                int n = list_count(cls);
                for (int j = 0; j < n; ++j) {
                    int32_t c = 0;
                    if (auto* cr = list_item(cls, j); cr && get_i32(cr, "colorNo", c)) fr.o1_colors.push_back(c);
                }
            }
        }
    // The colours of every outfit a carrier can be (the setting can change during the session), the current one's copied for use
    for (int fid : g_fighters) {
        auto& fr = g_f[fid];
        for (int cn = carrier::kOutfit1; cn <= carrier::kDriveTech; ++cn) {
            auto r = rid_of[fid].find(cn);
            if (fr.colours.count(cn) || r == rid_of[fid].end()) continue;
            auto* cls = call_obj(m_cols, tm, { arg_i32(r->second), arg_bool(false) });
            if (!cls) continue;
            std::set<int> cs;
            int n = list_count(cls);
            for (int j = 0; j < n; ++j) {
                int32_t c = 0;
                if (auto* cr = list_item(cls, j); cr && get_i32(cr, "colorNo", c)) cs.insert(c);
            }
            if (!cs.empty()) fr.colours[cn] = cs;
        }
        set_carrier(fid);
    }
    g_bc_done = std::all_of(g_fighters.begin(), g_fighters.end(), [](int fid) { return g_f[fid].carrier < 0 || g_f[fid].base_known; });
    if (g_bc_done) logf("costumes: %s colours read", carriers_text().c_str());
}

// Colour records of the slots, cloned from the game's own (a record made from scratch is refused
// by IsValidItem): 10 per slot, ids 9000 + slot index * 10 + colour, in
// TableDataManager.FighterCostumeColorUserDataDict, owned in the colour inventory.
void insert_colors() {
    if (g_colors_done) return;
    auto* tm = api().get_managed_singleton("app.TableDataManager");
    if (!tm) return;
    Obj* dict = nullptr;
    for (auto* t = tm->get_type_definition(); t && !dict; t = t->get_parent_type())
        for (auto* f : t->get_fields())
            if (f && f->get_name() && strstr(f->get_name(), "FighterCostumeColorUserDataDict")) {
                void* p = f->get_data_raw(tm, false);
                dict = p ? *reinterpret_cast<Obj**>(p) : nullptr;
                break;
            }
    if (!dict) return;
    Obj* sample = call_obj(dict, "get_Item", { arg_i32(1) });
    if (!sample) return;
    std::map<int, Obj*> models;
    if (auto* lst = call_obj(tm, "GetFighterCostumeColors", { arg_i32(1), arg_bool(false) })) {
        int n = list_count(lst);
        for (int i = 0; i < n; ++i) {
            int32_t c = 0;
            if (auto* m = list_item(lst, i); m && get_i32(m, "colorNo", c)) models[c] = m;
        }
    }
    auto* im = api().get_managed_singleton("app.InventoryManager");
    auto* col_inv = im ? get_obj(im, "_Color") : nullptr;
    int added = 0, present = 0, owned = 0;
    for (size_t i = 0; i < g_slots.size(); ++i) {
        // the Random outfit: one colour, the one value of its Color row (named Random: post_color_list); a list of one is what
        // the game itself gives an outfit whose other colours are not unlocked yet
        for (int c = 0; c < (g_slots[i].random ? 1 : 10); ++c) {
            int id = 9000 + static_cast<int>(i) * 10 + c;
            bool ok = false;
            if (ui::dict_contains(dict, id, &ok) && ok) ++present;
            else if (auto mi = models.find(c); mi != models.end()) {
                Obj* rec = ui::clone(mi->second);
                Obj* holder = rec ? ui::clone(sample) : nullptr;
                if (rec && holder) {
                    ui::set_i64(rec, "id", id); ui::set_i64(rec, "ManageId", id);
                    ui::set_i64(rec, "fighterCostumeId", g_slots[i].record_id);
                    ui::set_i64(rec, "isDefault", 1); ui::set_i64(rec, "colorNo", c); ui::set_i64(rec, "isBundleCostume", 0);
                    ui::set_i64(holder, "RefCount", 1);
                    ui::set_ref(holder, "RecordData", rec);
                    ui::dict_add(dict, id, holder);
                    if (wjournal::on()) wjournal::log("BOOT_COLOR dict_add dict=%p id=%d holder=%p rec=%p costId=%d color=%d",
                        (void*)dict, id, (void*)holder, (void*)rec, g_slots[i].record_id, c);
                    ++added;
                }
            }
            if (col_inv) {
                bool ok2 = false;
                bool has = call_bool(col_inv, "ExistsSaveData", { arg_i32(id) }, &ok2);
                if (ok2 && !has && call_bool(col_inv, "AddSaveData", { arg_i32(id) })) {
                    if (wjournal::on()) wjournal::log("BOOT_COL_OWN obj=%p AddSaveData id=%d", (void*)col_inv, id);
                    ++owned;
                }
            }
        }
    }
    g_color_dict = dict;
    g_colors_done = true;
    g_color_cursor = kColorMin;
    logf("costumes: colour records added %d, present %d, owned %d", added, present, owned);
}

// The loader's colour squares, on a list of the clone's own (GetRange copies the list, every colour
// entry is cloned): the original outfit's squares stay as they are.
// Ported to slots::ui (SL-08): clone, set_color, list_set, set_ref.
int apply_swatches(Obj* clone, const Slot& s) {
    Obj* cds = get_obj(clone, "ColorDatas");
    int n = list_count(cds);
    if (!cds || n <= 0) return 0;
    Obj* copy = ui::list_range(cds, 0, n);
    if (!copy) return 0;
    int done = 0;
    for (int i = 0; i < n; ++i) {
        Obj* e = list_item(copy, i);
        int32_t idx = -1;
        if (!e || !get_i32(e, "ColorIndex", idx) || idx < 0 || idx > 9 || !s.sw_ok[idx]) continue;
        Obj* ne = ui::clone(e);
        if (!ne) continue;
        if (ui::set_color(ne, "Color00", s.sw[idx][0]) && ui::set_color(ne, "Color01", s.sw[idx][1])) {
            ui::list_set(copy, i, ne);
            ++done;
        }
    }
    ui::set_ref(clone, "ColorDatas", copy);
    return done;
}

// Without a SelectFighterUIData entry for a slot, GetFighterCostumeColorData returns nothing and
// the colour spin of the select screen locks: each slot gets a clone of Outfit 1's entry
void insert_select_ui() {
    if (g_ui_done) return;
    auto* gm = api().get_managed_singleton("app.GuiManager");
    auto* mgr = gm ? get_obj(gm, "<SelectFighterUIData>k__BackingField") : nullptr;
    auto* ml = mgr ? get_obj(mgr, "ManagedList") : nullptr;
    if (!ml || list_count(ml) == 0) return;
    int n = 0, colored = 0;
    for (int fid : g_fighters) {
        auto* lst = call_obj(mgr, "GetData_Fighter", { arg_i32(fid) });
        auto* cd = lst ? get_obj(lst, "CosDatas") : nullptr;
        auto* base = call_obj(mgr, "GetData_Costume", { arg_i32(fid), arg_i32(0) });
        if (!cd || !base) continue;
        for (auto& [cos, idx] : g_slot_of[fid]) {
            if (call_obj(mgr, "GetData_Costume", { arg_i32(fid), arg_i32(cos) })) continue;
            Obj* cl = ui::clone(base);
            if (!cl) continue;
            ui::set_i64(cl, "CostumeId", cos);
            if (g_slots[idx].has_sw) colored += apply_swatches(cl, g_slots[idx]);
            ui::list_add(cd, cl);
            if (wjournal::on()) wjournal::log("BOOT_UI list_add list=%p clone=%p F%d v%d", (void*)cd, (void*)cl, fid, cos);
            ++n;
        }
    }
    g_ui_done = true;
    logf("costumes: select screen data added for %d slots, %d colour squares", n, colored);
}

// ---------------------------------------------------------------------------------------------
// Online alias: the player's fighter wears its slot, the save and the network keep the carrier (Outfit 1)
// ---------------------------------------------------------------------------------------------
//
// The battle description (bFlowManager -> flow map -> m_desc) has one FighterDesc per fighter. Its Costume and
// Color are what the save and the network hold (the carrier); next to them the game keeps a local override
// (FighterDesc.SetOverwriteDesc / GetCostume / ResetOverwriteDesc) and builds the fighter's visual from it
// (BattleFlowMap.setupFighterAsset). The fighters' files are asked for with the raw Costume, one request per
// fighter (BattleFlowMap.requestNotManagedFighterAssetLoad / ...Unload(fighter, class, costume, n)).
// So when the game asks for the files of a character's carrier and the player controls that character in it with
// a slot as the intent, the slot's files are asked for too, right after the carrier's (whose request goes on: in a
// mirror on the carrier the opponent is built from it), and the player's FighterDesc gets the slot (and its colour)
// as its override at once (the VS screen builds its models from the description before the fighters, 22/10: it
// showed Outfit 1); just before the fighters are built it is checked again, kept only if the slot's files are held. The slot's files are unloaded
// with the last of the carrier's the game holds: the two requests of a mirror are the same, so the plugin counts
// them (22/10, Training: the opponent's change of outfit unloaded the slot under the player's fighter, invisible).
// Seen in Training 22/10: the override alone gave an invisible fighter (the carrier's files, the slot's visual);
// with the slot's files asked for, the player's Ken wore the slot and the other Ken, in Outfit 1 too, Outfit 1.
// Before 1.15 the alias copied the slot's visual manifest over the carrier's; the two fighters of a mirror share
// that manifest (both wore the slot, 22/10), so a mirror on the carrier was not aliased.
// The hooks run on the flow map's own thread (its scene start), which is not the LateUpdateBehavior one: they read
// and write the description there and call the game's requests themselves, as the game does on that thread (the
// alias's own state is under a lock: the tick clears it between battles).
// The game keeps an override past the battle (one survived the description's reset to its defaults, 22/10): every
// override the plugin set is removed when its slot's files are unloaded and when fighters are built without it,
// never while the fighter built from it is on screen (taken off when Battle Settings opened from Training's pause
// menu, the game crashed 18 s later, 22/10).

// The character select screen mounts and unmounts outfits itself; the runtime costume options ask (rto.cpp)
bool select_screen_active() {
    auto* fm = api().get_managed_singleton("app.UIFlowManager");
    auto* hs = fm ? get_obj(fm, "_Handles") : nullptr;
    static std::unordered_map<TD*, bool> is_select;
    int n = list_count(hs);
    for (int i = 0; i < n; ++i) {
        auto* h = list_item(hs, i);
        auto* prm = h ? get_obj(h, "<Param>k__BackingField") : nullptr;
        auto* td = prm ? prm->get_type_definition() : nullptr;
        if (!td) continue;
        auto it = is_select.find(td);
        if (it == is_select.end()) {
            auto nm = td->get_full_name();
            it = is_select.emplace(td, nm.find("UIFlowUI105") != std::string::npos || nm.find("SelectFighter") != std::string::npos).first;
        }
        if (it->second) return true;
    }
    return false;
}

Method *m_fd_set_ow = nullptr, *m_fd_reset_ow = nullptr, *m_fd_get_cos = nullptr;
Method *m_req_load = nullptr, *m_req_unload = nullptr, *m_req_managed = nullptr;
std::atomic<DWORD> g_game_thread{0};   // the LateUpdateBehavior thread (tick), for the log
bool g_menu_open = false;

// For tests: with reframework/data/SF6_CostumeSlots_data/alias_everywhere.txt present at start, the modes that pick
// costumes on a select screen are aliased too (the Training shortcut of Fighting Ground loads its fighters the way
// online matches do), so the alias can be tried offline.
bool alias_everywhere() {
    static const bool on = GetFileAttributesA("reframework/data/SF6_CostumeSlots_data/alias_everywhere.txt") != INVALID_FILE_ATTRIBUTES;
    return on;
}

// The carrier's files the game holds, per fighter and carrier: its loads minus its unloads of them (one per fighter
// wearing it). Per carrier: the setting may change while files of the former one are held.
std::map<std::pair<int, int>, int> g_held;
// Slots whose files the plugin asked for next to a carrier's and not unloaded yet, per fighter: never more than the
// game holds of that carrier, so they go once every fighter in it is gone (a mirror's opponent leaving keeps them). Each
// one names the flow map it was asked of (alias_files.hpp: they count for the fighters that flow map builds)
using Extra = alias_files::Extra;
std::map<int, std::vector<Extra>> g_extra;
// Online matches ask for the fighters' files as managed files (requestManagedFighterAssetLoad, no unload: the game
// releases them itself). The slot's asked for that way, per fighter: in the current batch of requests (until the
// fighters are built), and the last one (a rematch builds the fighters again without asking for files)
std::map<int, int> g_mbatch;            // fighter -> slot files asked for as managed files since fighters were last built
std::map<int, int> g_mlive;             // fighter -> slot of the last managed request
// A new batch of managed requests (the first one after fighters were built) is a new match: the slot files of the
// last one are the game's to release, they no longer count (23/10, user log: a Custom Room match on another character,
// then back on the slot's character with the network holding Outfit 1: no request of the carrier, and the fighters
// were built with the slot's override on files released two matches before: connection error)
bool g_mbatch_open = false;
ULONGLONG g_mbatch_at = 0;              // the open batch's last managed request (a batch whose fighters are never built ends)
// The FighterDescs the plugin gave a slot as their override (seq: the order they were dressed in)
struct Dressed { int fid, slot, color; uint32_t seq; int over; };   // over: the outfit the game shows, declared to the core with it
// Each FighterDesc here is held (add_ref in dress, release in undress): the plugin takes the override off later, at the next
// fighters' build, and the game may have dropped that description by then (a ranked match's: its VS screen's description
// freed before the battle's fighters were built, 09/11: ResetOverwriteDesc ran on freed memory, an access violation
// REFramework caught). Held, its memory stays valid; whether the game still holds it is game_holds.
std::map<Obj*, Dressed> g_dressed;
// A dressed description the game still holds (a reference besides the plugin's own)
bool game_holds(Obj* o) { return o && o->is_managed_object() && o->get_ref_count() > 1; }
uint32_t g_dress_seq = 0;
Obj* g_reload_desc = nullptr;           // the description of a reload (SetupReloadBattleAsset), until fighters are built
Obj* g_reload_map = nullptr;            // the flow map that set that reload up
thread_local bool g_in_request = false; // the plugin's own request, seen by its hooks: let through
std::atomic<bool> g_thread_told{false};
std::string g_alias_sig;                // the last alias line (logged when it changes)

int arg_int(void* a) { return static_cast<int32_t>(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(a))); }

// A battle description: its fighters, which of them the player controls (online the fighter of our session member,
// offline a fighter on a pad: the training dummy and the CPU have PadId -1; a replay has none), and whether its mode
// picks costumes on a select screen (app.EGameMode, one byte: 1 Arcade, 2 Training, 3 and 4 Versus, 19 Team
// Battle), where a fighter in its carrier really wears it (Sagat's Drive Tech picked in Training, 04/10).
struct DescFighter { Obj* fd; int fid, cos, color; bool ours; int team, pad, member, ctrl; };
struct DescInfo {
    std::vector<DescFighter> f;
    int mode = 0, self = -1;
    bool picked = false, net = false, room = false;
    // a V-Rival match: what the player's fighter (`own_fid`) wears in it, chosen for that match (vrival_load), in place of
    // Battle Settings' choice; null elsewhere
    const vrival::Worn* own = nullptr;
    int own_fid = -1;
    bool is_own(const DescFighter& x) const { return own && x.ours && x.fid == own_fid; }
};
bool g_room_load = false;              // the last load was a Custom Room's training area
// The fighters' files asked for (requests of the game, any fighter; a reload set up) and what the last fighters were
// built from (setupFighterAsset's description): rto's VS screen search reads them (training_built)
std::atomic<uint32_t> g_fighter_requests{ 0 };
std::atomic<int> g_built_mode{ -1 };    // app.EGameMode of the last fighters' description, -1 unknown
std::atomic<bool> g_built_net{ false };
std::atomic<uint32_t> g_built_requests{ 0 };   // g_fighter_requests when they were built
// The last load the hooks saw (numbers only, read on the game thread by load_fighters): the flow map of a request of
// the fighters' files, or the description the fighters are built from (setupFighterAsset; cleared by the next request)
std::atomic<Obj*> g_load_map{ nullptr };
std::atomic<Obj*> g_load_desc{ nullptr };
bool read_desc(Obj* desc, DescInfo& d, bool at_load) {
    if (!desc || !alive(desc)) return false;
    uint8_t mode = 0;
    if (auto* rule = get_obj(desc, "Rule"))
        if (auto* p = field_ptr(rule, "GameMode")) mode = *static_cast<uint8_t*>(p);
    d.mode = mode;
    d.picked = (mode == 1 || mode == 2 || mode == 3 || mode == 4 || mode == 19) && !alias_everywhere();
    int32_t self = -1;
    get_bool(desc, "IsNetwork", d.net);
    get_i32(desc, "SelfSessionMemberindex", self);
    d.self = self;
    auto* teams = get_obj(desc, "Teams");
    int nt = list_count(teams);
    for (int t = 0; t < nt; ++t) {
        auto* team = list_item(teams, t);
        auto* fs = team ? get_obj(team, "Fighters") : nullptr;
        int nf = list_count(fs);
        for (int i = 0; i < nf; ++i) {
            auto* f = list_item(fs, i);
            int32_t fid = 0, cos = -1, col = 0, pad = -1, member = -1, ctrl = -1;
            if (!f || !get_i32(f, "FighterId", fid)) continue;
            get_i32(f, "Costume", cos); get_i32(f, "Color", col); get_i32(f, "PadId", pad); get_i32(f, "SessionMemberIndex", member);
            if (auto* p = field_ptr(f, "CtrlType")) ctrl = *static_cast<uint8_t*>(p);
            d.f.push_back({ f, fid, cos, col, d.net ? (self >= 0 && member == self) : pad >= 0, t, pad, member, ctrl });
        }
    }
    // The training area of a Custom Room: Training (game mode 2), offline, but its fighters are loaded before any of
    // them has a pad (a Training of the player's own has P1 on pad 0, 22/10) and the player's outfit comes from
    // Battle Settings. The player is P1 (team 0). Decided when the files are asked for: the fighters are built from
    // another description, where pads may be given already (22/10).
    const bool no_pads = std::none_of(d.f.begin(), d.f.end(), [](const DescFighter& f) { return f.pad >= 0; });
    if (at_load) g_room_load = !d.net && mode == 2 && no_pads;
    if (!d.net && mode == 2 && (no_pads || (!at_load && g_room_load))) {
        d.room = true;
        d.picked = false;
        for (auto& f : d.f) f.ours = f.team == 0;
    }
    return true;
}

// The slot the player's fighter of `fid` wears over its carrier now (0: none): a slot the player sees, chosen in
// Battle Settings (never while it is open). Random: what it drew for this battle when this PC must wear it (`d`: online the
// set's, one of ours or a game outfit the match does not hold; elsewhere the next draw when it is one of ours: a game outfit
// drawn is in the save, the game wears it itself).
int wanted_slot(int fid, const DescInfo* d = nullptr) {
    if (d && d->own && d->own_fid == fid) return d->own->slot;
    auto in = g_intent.find(fid);
    if (in == g_intent.end() || !in->second.slot || g_menu_open) return 0;
    if (!is_random(fid, in->second.slot)) return wearable(fid, in->second.slot) ? in->second.slot : 0;
    if (d && d->net) {                     // the set's draw, when this PC wears it over what the match holds (rand_bind)
        auto s = g_rand_set.find(fid);
        if (s == g_rand_set.end() || !s->second.bound || !s->second.local) return 0;
        const int c = s->second.set.costume;
        return c > 0 && rand_allowed(fid, c) && (is_slot(fid, c) ? is_mod_slot(fid, c) && shown(fid, c) : !unknown_outfit(fid, c)) ? c : 0;
    }
    const rnd::Draw w = rand_worn(fid, false);
    return w.valid() && rand_allowed(fid, w.costume)
           && ((is_mod_slot(fid, w.costume) && shown(fid, w.costume)) || alias_game(fid, w.costume)) ? w.costume : 0;
}
// The colour the player's fighter wears with that slot, as drawn (rnd::is_entry: one of the Color Mod's entries): the one
// chosen with it, Random's drawn one, a Random colour's (Battle Settings), else the description's
int wanted_value(const DescInfo& d, const DescFighter& f) {
    if (d.is_own(f)) return d.own->value;
    auto in = g_intent.find(f.fid);
    if (in != g_intent.end() && is_random(f.fid, in->second.slot)) {
        const rnd::Draw w = rand_worn(f.fid, d.net);
        return w.valid() && w.color >= 0 ? w.color : f.color;
    }
    if (in != g_intent.end() && in->second.slot)
        if (const int v = rand_slot_colour(f.fid, in->second.slot, d.net); v >= 0) return v;
    return in != g_intent.end() && in->second.color >= 0 ? in->second.color : f.color;
}

// An outfit the network holds as it is (Outfit 1, one the account owns) worn in a colour the network may not hold (Battle
// Settings, Random, a Random colour; Wael 24/11/2026: a colour the account does not really own): the colour the player's fighter
// wears on this PC over the Color 1 / 2 the match holds; -1 none. No files to ask for: the outfit's own.
int colour_only(const DescInfo& d, const DescFighter& f) {
    if (g_menu_open || !f.ours || d.picked || !outfit_sendable(f.fid, f.cos) || wanted_slot(f.fid, &d)) return -1;
    int c = -1;
    auto in = g_intent.find(f.fid);
    if (d.is_own(f)) c = d.own->value;
    else if (in != g_intent.end() && is_random(f.fid, in->second.slot)) {
        const rnd::Draw w = rand_worn(f.fid, d.net);
        if (w.valid() && w.costume == f.cos) c = w.color;
    } else if (const int v = rand_slot_colour(f.fid, f.cos, d.net); v >= 0) c = v;
    else if (const rnd::Draw* n = rand_colour_of(f.fid); n && n->costume == f.cos) {
        // a Random colour of this outfit whose set was not taken (the match holds another colour): what the match holds, never the
        // colour chosen before the Random colour was (the intent keeps it)
    } else if (in != g_intent.end() && !in->second.slot) c = in->second.color;
    return c >= 0 && !rnd::is_entry(c) && !colour_sendable(f.fid, f.cos, c) && c != f.color ? c : -1;
}

// ---- the fighter profile asked for again between sets (profile_resend_logic.hpp) ----
// settings.json "resend_profile", or Random chosen; followed when "Outfit Others See" changes. Off: nothing below runs.
std::atomic<resend::Mode> g_rs_mode{ resend::Mode::Off };
bool g_rs_off = false;                  // off once what is due has been sent or given up (Random left for another choice)
// The flow maps of an online match, each with an end of its own (OnlineMatchFlowMap: ranked, casual, rooms)
struct OnlineEnd { const char* type; TD* td = nullptr; Method* end = nullptr; bool on = false; };   // on: its hook is in
OnlineEnd g_rs_ends[] = { { "app.network.OnlineMatchFlowMap" }, { "app.network.OnlineTeamBattleFlowMap" }, { "app.battle.OnlineTrainingFlowMap" } };
bool resend_watched(Obj* map) {
    TD* td = alive(map) ? map->get_type_definition() : nullptr;
    for (auto& e : g_rs_ends) if (e.on && td == e.td) return true;
    return false;
}
// Under g_alias_mx: what the last profile the game sent held, how the game asks for one, and when we do (resend_tick, game thread)
resend::Ledger g_rs_book;
resend::Asker g_rs;
uint64_t g_rs_sent_at = 0;              // GetTickCount64 of the last profile sent
std::set<int> g_others_played;          // characters whose slot was worn in an online set since the last one ended (others_next)
bool g_others_over = false;             // ... and that set is over
// A match holds this outfit for the player's fighter: the last profile's, or an older one's. A mirror tells nothing (the game
// changes a fighter's colour there).
void resend_match(int fid, const DescFighter& mine, const DescInfo& d) {
    if (g_rs_mode == resend::Mode::Off || !g_rs_book.any()) return;
    for (auto& f : d.f) if (f.fid == fid && !f.ours) return;
    const resend::Worn* s = g_rs_book.sent(fid);
    if (!s) return;
    const resend::Worn sent = *s;
    const bool same = g_rs_book.match(fid, { mine.cos, mine.color });
    g_rs.match(same);
    logf("[F%d] profile: the match holds %s colour %d: %s (sent %llu s ago: %s colour %d)%s", fid, ownership::outfit_label(mine.cos).c_str(),
         mine.color, same ? "what the last profile sent" : "NOT what the last profile sent, it came too late or was not taken",
         (GetTickCount64() - g_rs_sent_at) / 1000, ownership::outfit_label(sent.cos).c_str(), sent.col,
         g_rs.stopped() ? ": asking does nothing here, not asked again in this session" : "");
}

// Once per match and character, whatever is worn: does it hold what was sent?
std::set<int> g_rs_batch;               // characters looked at in this batch of managed requests
void resend_judge(int fid, const DescInfo& d) {
    if (!d.net || g_rs_batch.count(fid)) return;
    for (auto& f : d.f) if (f.fid == fid && f.ours) { g_rs_batch.insert(fid); resend_match(fid, f, d); return; }
}

// A match's first managed load of the player's fighter of `fid` (a new opponent): Random's next draw is taken for the whole set,
// unless the match holds another game outfit than the one drawn (random_logic.hpp bind_set), and the one after is made
std::set<int> g_rand_batch;             // characters whose set was taken in this batch of managed requests (until fighters are built)
void rand_bind(int fid, const DescInfo& d) {
    if (!d.net || !rand_intent(fid) || g_rand_batch.count(fid)) return;
    const DescFighter* mine = nullptr;
    for (auto& f : d.f) if (f.fid == fid && f.ours) { mine = &f; break; }
    if (!mine) return;
    g_rand_batch.insert(fid);
    rand_ensure_next(fid, "a match begins");
    rnd::Fighter& rf = g_rand[fid];
    const rnd::Bind b = rnd::bind_set(rf.next, rand_local(fid, rf.next), mine->cos, mine->color);
    g_rand_set[fid] = { b.set, true, b.local };
    if (b.consumed) {
        logf("[F%d] Random: this set wears %s %s%s", fid, rand_name(fid, b.set.costume).c_str(), rand_colour_name(fid, b.set.costume, b.set.color).c_str(),
             !b.local ? (colour_sendable(fid, b.set.costume, b.set.color) || rnd::is_entry(b.set.color)
                             ? " (what the opponent sees)" : " (the opponent sees the outfit in Color 1, this colour on this PC)")
                      : rand_local(fid, b.set) ? " (on this PC: the opponent sees what the match holds)"
                      : " (on this PC: no fighter profile sent since the draw, the opponent sees what the match holds)");
        if (!b.local) rand_wear_entry(mine->team + 1, fid, b.set.costume, b.set.color, "this set");   // (the alias's: as it dresses)
        rf.next = rand_draw(fid, "the next set");
    } else {
        logf("[F%d] Random: the match holds %s, not %s drawn (no fighter profile sent since the draw, and Outfit 1 cannot be "
             "worn over another): this set wears it, the draw waits for the next one", fid, ownership::outfit_label(mine->cos).c_str(),
             rand_name(fid, rf.next.costume).c_str());
    }
}
// The same for Battle Settings' Random colour: its next colour is taken for the set when the match holds it (random_logic.hpp
// bind_colour) or when the alias wears the outfit (a slot: on this PC whatever the match holds), and the one after is made. An
// entry is dressed by the Color Mod on this PC (the alias's: as it dresses).
std::set<int> g_rand_cbatch;            // characters whose colour set was taken in this batch of managed requests
void rand_bind_colour(int fid, const DescInfo& d) {
    const rnd::Draw* n = rand_colour_of(fid);
    if (!d.net || !n || rand_intent(fid) || g_rand_cbatch.count(fid)) return;
    const DescFighter* mine = nullptr;
    for (auto& f : d.f) if (f.fid == fid && f.ours) { mine = &f; break; }
    if (!mine) return;
    g_rand_cbatch.insert(fid);
    const int slot = intent_slot(fid);
    if (slot && slot != n->costume) return;
    const int cos = n->costume;
    rand_ensure_next_colour(fid, cos, "a match begins");
    const rnd::Draw next = *rand_colour_of(fid);
    const bool local = slot || (!rnd::is_entry(next.color) && !colour_sendable(fid, cos, next.color));
    const rnd::Bind b = local ? rnd::Bind{ next, true, true } : rnd::bind_colour(next, mine->cos, mine->color);
    if (!b.consumed) {
        g_rand_cset.erase(fid);
        logf("[F%d] Random colour: the match holds %s colour %d, not %s drawn (no fighter profile sent since the draw): this set "
             "wears it, the draw waits for the next one", fid, ownership::outfit_label(mine->cos).c_str(), mine->color,
             rand_colour_name(fid, cos, next.color).c_str());
        return;
    }
    g_rand_cset[fid] = b.set;
    logf("[F%d] Random colour: this set wears %s of %s%s", fid, rand_colour_name(fid, cos, b.set.color).c_str(), rand_name(fid, cos).c_str(),
         local ? " (the alias's, on this PC)" : rnd::is_entry(b.set.color) ? " (on this PC: the opponent sees colour 02)" : " (what the opponent sees)");
    if (!local) rand_wear_entry(mine->team + 1, fid, cos, b.set.color, "this set");
    g_rand[fid].next_colour = { cos, rand_draw_colour(fid, cos, nullptr, "the next set") };
}
// Offline the player's fighter comes in the save's outfit, the carrier. Online in what the network holds: the carrier,
// or another outfit when the server had another one (the Custom Room took Outfit 1 for a slot, 23/10): the slot is
// worn over it all the same (the intent is the slot, others see that outfit).
bool wears_slot(const DescInfo& d, const DescFighter& f, int slot) {
    return slot && f.ours && !d.picked && (d.net || stands_in(f.fid, f.cos));
}
// The slot's files asked for next to the carrier's: online only the managed ones of that battle count (the not managed
// ones belong to the scene being left, a Custom Room's training area: the game unloads them while the online fighters
// load, 23/10)
bool slot_held(int fid, int slot, bool online_only = false) {
    if (auto m = g_mlive.find(fid); m != g_mlive.end() && m->second == slot) return true;
    if (online_only) return false;
    auto ex = g_extra.find(fid);
    if (ex == g_extra.end()) return false;
    for (auto& x : ex->second) if (x.slot == slot) return true;
    return false;
}
// The slot's files held for the fighters being built now. Online: the managed ones (this match's, or the last match's for a
// rematch, which builds the fighters again without asking for files). Offline: the ones asked for next to the carrier's, or
// managed ones asked for in this batch; never the last online match's managed files, the game released them after that
// match (22/11, A.K.I. in Rival AI after an online match: no request of her files at all, the slot worn on the strength of
// the online match's, an invisible fighter, two instant KOs).
// Online also the not managed ones asked of the flow map that builds these fighters (`map`): a spectated match asks for its
// fighters that way (app.battle.SpectateFlowMap, 28/11: the slot was dressed for its files, then taken off at the build,
// "no character", see alias_files.hpp).
bool slot_held_now(int fid, int slot, bool online, Obj* map) {
    bool managed = false;
    if (auto m = g_mlive.find(fid); m != g_mlive.end() && m->second == slot) {
        if (online) managed = true;
        else if (auto b = g_mbatch.find(fid); b != g_mbatch.end() && b->second > 0) managed = true;
    }
    static const std::vector<Extra> none;
    auto ex = g_extra.find(fid);
    return alias_files::held_for_build(online, managed, ex == g_extra.end() ? none : ex->second, slot, map);
}
// ---- the CPU battles of the Battle Hub: the Learning AI match ("V-Rival", game mode 22), the exam (20), a cabinet's CPU (21) ----
// app.battle.CpuBattleFlowMapBase.LoadBattleAsset asks for each fighter's files itself, from FighterDesc.Costume alone: none of
// BattleFlowMap's requests runs, and the costume override is not read (PC1, 22/11: static app.constant.scn.getFighterPath(fid,
// class, costume, 0), then FlowMapBase.requestLoadAssets). The fighters are then built from the override all the same
// (setupFighterAsset: getFighterPath(FighterDesc, true)): a slot worn there had no files, an invisible fighter and two instant KOs
// (Wael 22/11, A.K.I. Young). So when that flow map loads its fighters, the player's fighter is dressed and the slot's paths (the
// game's own, from the dressed description) are asked of the same flow map, next to the carrier's: it counts them as its own and
// releases them when it ends (FlowMapBase.onEnd), nothing to mirror.
Method* m_scn_path_fd = nullptr;       // static app.constant.scn.getFighterPath(app.battle.FighterDesc, Boolean isOverrideCostume)
Method* m_req_assets = nullptr;        // app.FlowMapBase.requestLoadAssets(IEnumerable<String>, is_activate, priority, is_scene_asset, is_all_candidate, sync)
struct MapContent { Obj* map = nullptr; std::map<int, int> slots; };   // fighter -> the slot whose files that flow map holds
MapContent g_content;                  // under g_alias_mx
bool content_held(Obj* map, int fid, int slot) {
    if (!map || g_content.map != map) return false;
    auto it = g_content.slots.find(fid);
    return it != g_content.slots.end() && it->second == slot;
}
void alias_line(int fid, const char* what, const DescInfo& d) {
    char sig[512];
    snprintf(sig, sizeof sig, "F%d %s (%s, game mode %d%s)", fid, what, d.net ? "online" : "offline", d.mode, d.room ? ", a Custom Room's training area" : "");
    if (sig != g_alias_sig) { logf("costumes: alias, %s", sig); g_alias_sig = sig; }
}

// The player's fighter gets the slot (and its colour, wanted_color) as its override; false if the game refused it
void declare_effective(int fid, int over);
bool dress(const DescFighter& f, int slot, int col) {
    auto dr = g_dressed.find(f.fd);
    auto now = call(m_fd_get_cos, f.fd);
    if (dr != g_dressed.end() && dr->second.slot == slot && dr->second.color == col && dr->second.over == f.cos && !now.exception_thrown
        && static_cast<int32_t>(now.dword) == slot) return true;
    auto r = call(m_fd_set_ow, f.fd, { arg_i32(slot), arg_i32(col) });
    if (wjournal::on()) wjournal::log("ALIAS_SET fd=%p F%d v%d c%d ok=%d", (void*)f.fd, f.fid, slot, col, r.exception_thrown ? 0 : 1);
    if (r.exception_thrown) { logf("[F%d] alias: the game refused the override", f.fid); return false; }
    const int over = dr != g_dressed.end() ? dr->second.over : f.cos, whose = dr != g_dressed.end() ? dr->second.fid : f.fid;
    if (g_dressed.insert_or_assign(f.fd, Dressed{ f.fid, slot, col, ++g_dress_seq, f.cos }).second) f.fd->add_ref();
    if (over != f.cos || whose != f.fid) declare_effective(whose, over);   // (the same FighterDesc, described with another outfit)
    ui::set_effective(f.fid, f.cos, slot, col);
    logf("[F%d] alias: the player's fighter wears slot v%02d colour %d over %s", f.fid, slot, col, ownership::outfit_label(f.cos).c_str());
    return true;
}
// dress, in the colour drawn for it (wanted_value): an entry rides on colour 02 and the Color Mod dresses it on this PC
bool dress_drawn(const DescInfo& d, const DescFighter& f, int slot) {
    const int v = wanted_value(d, f);
    if (!dress(f, slot, rnd::worn_colour(v))) { to_outfit1(f.fid, "the game refused the override"); return false; }
    rand_wear_entry(f.team + 1, f.fid, slot, v, "the alias's outfit");
    return true;
}

// What `fid` wears for the core over outfit `over` after an override was taken off. The core keeps one effective selection per fighter and
// outfit shown, shared by all its FighterDescs: a FighterDesc still dressed for that fighter (and alive) keeps it (the last dressed);
// cleared only when none is left. A Custom Room match: its description is dressed when its files are asked for, then the
// training area's is undressed when the match's fighters are built: clearing there left the match's fighter without its
// slot for the Color Mod (the game colour worn instead of a custom one, 27/10).
void declare_effective(int fid, int over) {
    const Dressed* still = nullptr;
    for (auto& [o, d] : g_dressed)
        if (d.fid == fid && d.over == over && (!still || d.seq > still->seq) && game_holds(o)) still = &d;
    if (!still) { ui::set_effective(fid, over, -1, -1); return; }
    ui::set_effective(fid, over, still->slot, still->color);
    logf("[F%d] alias: another FighterDesc of the player's still wears slot v%02d colour %d: still declared to the core",
         fid, still->slot, still->color);
}

// The override the plugin set, removed (the description is the game's again). `declare` false: the caller removes
// several and calls declare_effective once after.
void undress(Obj* fd, const char* why, bool declare = true) {
    auto it = g_dressed.find(fd);
    if (it == g_dressed.end()) return;
    const Dressed w = it->second;
    g_dressed.erase(it);
    if (fd->is_managed_object()) {                           // held since dress: valid memory, the game's or not
        auto r = call(m_fd_reset_ow, fd);
        if (wjournal::on()) wjournal::log("ALIAS_RESET fd=%p F%d v%d ok=%d (%s)", (void*)fd, w.fid, w.slot, r.exception_thrown ? 0 : 1, why);
    }
    fd->release();
    logf("[F%d] alias: slot v%02d taken off the player's fighter (%s)", w.fid, w.slot, why);
    if (declare) declare_effective(w.fid, w.over);
}

// ---- hooks: the fighters' files asked for and unloaded, the fighters built (BattleFlowMap) ----
void tell_thread() {
    if (g_thread_told.exchange(true)) return;
    logf("costumes: fighter files asked for on thread %lu (LateUpdateBehavior: %lu)", GetCurrentThreadId(), g_game_thread.load());
}

// The description a request of `map` loads fighters for: the reload that map set up, else its own (else the current
// flow map's). A reload whose fighters were never built through setupFighterAsset stayed set before 23/10, and the
// next battle's requests read it: in a Custom Room, a character changed in the training area, then an online match on
// the carrier read the training area's description (offline, game mode 2 = picked on a select screen): no alias at
// the VS screen, then the slot dressed at setupFighterAsset on the training area's files, which the game unloads
// there: connection error. A reload is now used only by its own flow map, for an offline or online battle like it.
Obj* request_desc(Obj* map) {
    Obj* own = map ? get_obj(map, "m_desc") : nullptr;
    if (!alive(own)) own = battle_desc();
    if (g_reload_desc) {
        bool rn = false, on = false;
        const bool same = map == g_reload_map && alive(g_reload_desc)
                          && (!own || (get_bool(g_reload_desc, "IsNetwork", rn), get_bool(own, "IsNetwork", on), rn == on));
        if (same) return g_reload_desc;
        logf("costumes: alias, a reload's description left behind (its fighters were not built from it): dropped");
        g_reload_desc = nullptr;
        g_reload_map = nullptr;
    }
    return own;
}

// The game asks for the files of `fid`'s carrier: the slot's files are asked for too, once per fighter of the
// player's that will wear it (the description of the battle, or of the reload being set up)
void on_carrier_load(Obj* map, int fid, int cos, int cls, int n) {
    ++g_held[{ fid, cos }];
    g_mlive.erase(fid);   // this battle's files are not managed ones
    DescInfo d;
    if (!read_desc(request_desc(map), d, true)) return;
    const int slot = wanted_slot(fid, &d);
    // (offline the request is the player's when it is of the outfit that fighter is in: a mirror's opponent may be in one that stood in earlier)
    const auto wears = [&](const DescFighter& f) { return f.fid == fid && wears_slot(d, f, slot) && (d.net || f.cos == cos); };
    int need = 0;
    for (auto& f : d.f) if (wears(f)) ++need;
    if (!need) {
        std::string what = d.picked ? "picked on a select screen" : !slot ? "no slot" : "not the player's";
        if (slot && !d.picked) {   // who the fighters are, for a battle where the player could not be told apart
            auto* td = map ? map->get_type_definition() : nullptr;
            what += " [" + (td ? td->get_full_name() : std::string("?")) + ", self " + std::to_string(d.self) + ":";
            for (auto& f : d.f) what += " F" + std::to_string(f.fid) + "/c" + std::to_string(f.cos) + " pad " + std::to_string(f.pad)
                                       + " member " + std::to_string(f.member) + " ctrl " + std::to_string(f.ctrl) + ";";
            what += "]";
        }
        alias_line(fid, what.c_str(), d);
        return;
    }
    // (this flow map's own requests only: another one's files go with it, a spectated match's flow map ends without
    // unloading its fighters, alias_files.hpp)
    const int have = alias_files::asked_by(g_extra[fid], slot, map);
    if (have >= need) return;
    g_in_request = true;
    auto r = call(m_req_load, map, { arg_i32(fid), arg_i32(cls), arg_i32(slot), arg_i32(n) });
    g_in_request = false;
    if (wjournal::on()) wjournal::log("ALIAS_LOAD map=%p F%d v%d cls=%d n=%d ok=%d", (void*)map, fid, slot, cls, n, r.exception_thrown ? 0 : 1);
    if (r.exception_thrown) { logf("[F%d] alias: the slot's files could not be asked for: no alias", fid); to_outfit1(fid, "the files could not be asked for"); return; }
    g_extra[fid].push_back({ slot, cls, n, cos, map });
    for (auto& f : d.f) if (wears(f)) dress_drawn(d, f, slot);
    alias_line(fid, ("slot v" + std::to_string(slot)).c_str(), d);
    if (d.net) {   // (an online battle that asks for its fighters' files not managed: a spectated match)
        auto* td = map ? map->get_type_definition() : nullptr;
        logf("[F%d] alias: slot v%02d's files asked of %s next to %s's (online, not managed: they count for the fighters this flow map builds)",
             fid, slot, td ? td->get_full_name().c_str() : "?", carrier_name(fid).c_str());
    } else logf("[F%d] alias: slot v%02d's files asked for next to %s's", fid, slot, carrier_name(fid).c_str());
}

// The game unloads the files of a carrier `cos` of `fid` it holds: the slot's asked for next to them go with the last
void on_carrier_unload(Obj* map, int fid, int cos) {
    int& held = g_held[{ fid, cos }];
    if (held > 0) --held;
    auto& ex = g_extra[fid];
    for (;;) {
        int with = 0;
        for (auto& x : ex) with += x.carrier == cos;
        if (with <= held) break;
        const int at = alias_files::unload_pick(ex, cos, map);   // (this flow map's own request first)
        if (at < 0) break;
        const Extra e = ex[at];
        ex.erase(ex.begin() + at);
        g_in_request = true;
        auto r = call(m_req_unload, map, { arg_i32(fid), arg_i32(e.cls), arg_i32(e.slot), arg_i32(e.n) });
        g_in_request = false;
        if (wjournal::on()) wjournal::log("ALIAS_UNLOAD F%d v%d ok=%d", fid, e.slot, r.exception_thrown ? 0 : 1);
        logf("[F%d] alias: slot v%02d's files unloaded with the last of %s's", fid, e.slot, ownership::outfit_label(cos).c_str());
        if (!slot_held(fid, e.slot)) {
            std::set<int> over;
            for (auto d = g_dressed.begin(); d != g_dressed.end();) {
                auto cur = d++;
                if (cur->second.fid == fid && cur->second.slot == e.slot) { over.insert(cur->second.over); undress(cur->first, "its files unloaded", false); }
            }
            for (int o : over) declare_effective(fid, o);
        }
    }
}

// ---- Random, picked on a select screen: the draws of a battle (see "Random") ----
// Per character, under g_alias_mx: the outfits drawn for a FighterDesc whose request is not seen yet (until the fighters are
// built), the last one drawn (a further request of Random's number), and the outfits loaded in place of Random's number (its
// unload unloads them, in the order they were loaded)
std::map<int, std::deque<int>> g_rand_pending;
std::map<int, int> g_rand_last;
std::map<int, std::deque<int>> g_rand_loaded;

// The FighterDescs drawn for in this batch of offline requests (a colour drawn as an entry leaves Color on 02: a further request
// of the files must not draw again), until the fighters are built; a batch older than 20 s is over (a load given up)
std::set<Obj*> g_rand_done;
bool g_rand_load_open = false;
ULONGLONG g_rand_load_at = 0;
constexpr int kColourModP2 = 91;       // the Color Mod's mark of a P2 on colour 02 in a mirror (its P2_VIRTUAL_ID): 02 too

// The select screen's draws (see "Random on a select screen" below), under g_alias_mx, from the select's start until the next
// select's: per (select player number, fighter) - a Team Battle player has several fighters - the draw made when the cursor landed
// on Random, made on a copy of the fighter's rounds and given in them only once a battle wears it (rnd::give_draw); the battle's
// team that wore it (a reload of that battle asks for its entry again)
struct SelDraw { int no = -1, fid = 0; rnd::Draw d; uint32_t seq = 0; bool given = false; int team = -1; };
std::map<std::pair<int, int>, SelDraw> g_sel_draw;
std::map<int, int> g_sel_fighter;      // select player number -> the fighter its screen set last
uint32_t g_sel_seq = 0;
// The Random colour drawn for each side of the select's battle ([1] P1, [2] P2: the Color Mod's sides): a reload of that battle
// (a stage changed, the training popup) asks for its entry again instead of drawing anew; the training popup's draw replaces it
struct SelColour { int fid = -1, cos = -1, v = -1; };
SelColour g_sel_colour[3];

// A new select screen: the last one's draws are over (in the hook, under the lock: a SetFighterSetting of the new screen in the
// same frame must not find the last screen's draw)
void rand_select_start() {
    std::lock_guard lk(g_alias_mx);
    size_t open = 0;
    for (auto& [k, s] : g_sel_draw) open += s.given ? 0 : 1;
    if (open) logf("costumes: Random: %zu draw%s of the last select screen never worn: not given in the rounds", open, open == 1 ? "" : "s");
    g_sel_draw.clear();
    g_sel_fighter.clear();
    g_sel_colour[1] = g_sel_colour[2] = SelColour{};
}

// What Battle Settings drew that the save holds and the game wears itself (an outfit the network may hold): the Random outfit's
// next draw, else the Random colour's next colour (any other outfit's is the alias's)
rnd::Draw rand_settings_draw(int fid) {
    if (rand_intent(fid)) {
        const rnd::Draw w = rand_worn(fid, false);
        return w.valid() && outfit_sendable(fid, w.costume) ? w : rnd::Draw{};
    }
    const rnd::Draw* n = rand_colour_of(fid);
    return n && !intent_slot(fid) ? *n : rnd::Draw{};
}

// The draws of an offline battle (Costume and Color written as a replay's are, replay_outfits.cpp: the game asks for that
// outfit's files and builds the fighter from it itself):
//   - every FighterDesc in a Random outfit: an outfit and its colour (not for the select's own description, `from_select`: its
//     screen loaded the outfit it drew, post_select_desc wrote it);
//   - picked on a select screen (Arcade: the player's fighters only, the CPU's colours are the game's), a FighterDesc on colour
//     02 whose side (team + 1: the Color Mod's P1 / P2) chose the Random value for that fighter and outfit: its colour. A reload
//     of the select's battle asks again for the entries its draws wore (the batch that began it cleared them).
// A colour another fighter of the same outfit wears in this battle is not drawn (the game's own rule: no mirror in one colour;
// an entry is colour 02). An entry drawn is dressed by the Color Mod on that side (rand_wear_entry).
// Elsewhere (Battle Settings' choice, offline: Combo Trials, the hub's...): the save holds what was drawn and the game wears
// it; an entry drawn there is dressed on the player's side.
void rand_dress_desc(Obj* desc, bool from_select = false) {
    struct One { Obj* f; int fid, cos, col, team, pad; bool pending; };
    std::vector<One> v;
    uint8_t mode = 0;
    if (Obj* rule = get_obj(desc, "Rule"))
        if (auto* p = field_ptr(rule, "GameMode")) mode = *static_cast<uint8_t*>(p);
    Obj* teams = get_obj(desc, "Teams");
    for (int t = 0, nt = list_count(teams); t < nt; ++t) {
        Obj* team = list_item(teams, t);
        Obj* fs = team ? get_obj(team, "Fighters") : nullptr;
        for (int i = 0, nf = list_count(fs); i < nf; ++i) {
            Obj* f = list_item(fs, i);
            int32_t fid = 0, cos = -1, col = 0, pad = -1;
            if (!f || !get_i32(f, "FighterId", fid) || !get_i32(f, "Costume", cos)) continue;
            get_i32(f, "Color", col);
            get_i32(f, "PadId", pad);
            v.push_back({ f, fid, cos, col, t, pad, false });
        }
    }
    const bool any_pad = std::any_of(v.begin(), v.end(), [](const One& o) { return o.pad >= 0; });
    const bool select_mode = mode == 1 || mode == 2 || mode == 3 || mode == 4 || mode == 19;
    const bool picked = select_mode && (any_pad || from_select);   // (a replay has no pad)
    const bool colours = colormod::battle_ok();
    auto worn = [](int col) { return col == kColourModP2 ? rnd::kEntryCarrier : col; };
    if (!picked && colours)
        for (const One& o : v) {
            if (o.pad < 0 || worn(o.col) != rnd::kEntryCarrier || is_random(o.fid, o.cos) || g_rand_done.count(o.f)) continue;
            g_rand_done.insert(o.f);
            const rnd::Draw w = rand_settings_draw(o.fid);
            if (w.valid() && w.costume == o.cos) rand_wear_entry(o.team + 1, o.fid, o.cos, w.color, "Battle Settings' draw");
        }
    // the select's battle again (a reload): the entries its draws wore asked for again, never drawn anew
    if (picked && colours)
        for (const One& o : v) {
            if (g_rand_done.count(o.f) || worn(o.col) != rnd::kEntryCarrier) continue;
            const int side = o.team + 1;
            for (auto& [k, s] : g_sel_draw)
                if (s.given && s.team == o.team && s.fid == o.fid && s.d.costume == o.cos && rnd::is_entry(s.d.color)) {
                    g_rand_done.insert(o.f);
                    rand_wear_entry(side, o.fid, o.cos, s.d.color, "the select's draw, asked again for this load");
                    break;
                }
            if (g_rand_done.count(o.f) || side < 1 || side > 2) continue;
            const SelColour& c = g_sel_colour[side];
            int cf = -1, cc = -1;
            if (c.fid == o.fid && c.cos == o.cos && rnd::is_entry(c.v) && colormod::random_choice(side, cf, cc) && cf == o.fid && cc == o.cos) {
                g_rand_done.insert(o.f);
                rand_wear_entry(side, o.fid, o.cos, c.v, "the Random colour drawn for this battle, asked again for this load");
            }
        }
    for (One& o : v) {
        if (g_rand_done.count(o.f)) continue;
        int cf = -1, cc = -1;
        o.pending = (is_random(o.fid, o.cos) && !from_select)
                    || (picked && colours && (mode != 1 || o.pad >= 0) && worn(o.col) == rnd::kEntryCarrier
                        && colormod::random_choice(o.team + 1, cf, cc) && cf == o.fid && cc == o.cos);
    }
    // a colour (as worn) another fighter of that fighter and outfit wears, the ones still to draw left out
    auto taken = [&](const One& me, int cos, int col) {
        for (const One& o : v)
            if (&o != &me && !o.pending && o.fid == me.fid && o.cos == cos && worn(o.col) == rnd::worn_colour(col)) return true;
        return false;
    };
    for (One& o : v) {
        if (!o.pending) continue;
        const int side = o.team + 1;
        if (is_random(o.fid, o.cos)) {
            const int was = o.cos;
            const rnd::Draw d = rand_draw(o.fid, "picked on a select screen: this battle", [&](int cos, int col) { return !taken(o, cos, col); });
            o.pending = false;
            g_rand_done.insert(o.f);
            if (!d.valid()) continue;              // nothing to draw (logged): the Random outfit's own files, Outfit 1's scene
            o.cos = d.costume;
            o.col = rnd::worn_colour(d.color);
            set_i32(o.f, "Costume", o.cos);
            set_i32(o.f, "Color", o.col);
            if (wjournal::on()) wjournal::log("RANDOM_DESC fd=%p F%d c%d -> c%d/%d", (void*)o.f, o.fid, was, d.costume, d.color);
            g_rand_pending[o.fid].push_back(d.costume);
            g_rand_last[o.fid] = d.costume;
            rand_wear_entry(side, o.fid, d.costume, d.color, "picked on a select screen: this battle");
        } else {
            const int c = rand_draw_colour(o.fid, o.cos, [&](int col) { return !taken(o, o.cos, col); }, "picked on a select screen: this battle");
            o.pending = false;
            g_rand_done.insert(o.f);
            if (!rnd::is_entry(c)) {               // a game colour: worn by the game (an entry: 02 stays, the Color Mod's P2 mark too)
                o.col = c;
                set_i32(o.f, "Color", c);
            }
            if (side == 1 || side == 2) g_sel_colour[side] = { o.fid, o.cos, c };   // kept for a reload of this battle
            if (wjournal::on()) wjournal::log("RANDOM_COLOUR fd=%p F%d c%d -> %d", (void*)o.f, o.fid, o.cos, c);
            rand_wear_entry(side, o.fid, o.cos, c, "picked on a select screen: this battle");
        }
    }
}
// The first offline request of a battle's files: the last battle's entries are over (not for a Custom Room's training area,
// mode 2 with no pad: the room's online set keeps its own), the FighterDescs drawn for before are forgotten
void rand_batch(Obj* desc) {
    const ULONGLONG now = GetTickCount64();
    const bool fresh = !g_rand_load_open || now - g_rand_load_at > 20000;
    g_rand_load_at = now;
    if (!fresh) return;
    g_rand_load_open = true;
    g_rand_done.clear();
    uint8_t mode = 0;
    if (Obj* rule = get_obj(desc, "Rule"))
        if (auto* p = field_ptr(rule, "GameMode")) mode = *static_cast<uint8_t*>(p);
    bool pads = false;
    Obj* teams = get_obj(desc, "Teams");
    for (int t = 0, nt = list_count(teams); t < nt && !pads; ++t) {
        Obj* team = list_item(teams, t);
        Obj* fs = team ? get_obj(team, "Fighters") : nullptr;
        for (int i = 0, nf = list_count(fs); i < nf; ++i) {
            int32_t pad = -1;
            if (Obj* f = list_item(fs, i); f && get_i32(f, "PadId", pad) && pad >= 0) { pads = true; break; }
        }
    }
    if (mode != 2 || pads) rand_clear_worn("a battle's fighters asked for");
}
// The game asks for a fighter's files (an offline battle): its description's Random outfits drawn, then this request of Random's
// number asks for the drawn outfit's files (the game read the number before the description changed) - or, when it asks for a
// drawn outfit's, the game read the description again: nothing more to do for it
void rand_on_load(Obj* map, int fid, void** argv) {
    // the description request_desc gives, without dropping a reload's (the alias's requests own that); never online
    Obj* own = map ? get_obj(map, "m_desc") : nullptr;
    if (!alive(own)) own = battle_desc();
    bool net = false;
    if (alive(own) && get_bool(own, "IsNetwork", net) && net) return;
    Obj* desc = g_reload_desc && map == g_reload_map && alive(g_reload_desc) ? g_reload_desc : own;
    if (!alive(desc) || (get_bool(desc, "IsNetwork", net) && net)) return;
    rand_batch(desc);
    rand_dress_desc(desc);
    const int cos = arg_int(argv[4]);
    auto& q = g_rand_pending[fid];
    if (!is_random(fid, cos)) {
        if (auto at = std::find(q.begin(), q.end(), cos); at != q.end()) q.erase(at);
        return;
    }
    int to = -1;
    if (!q.empty()) { to = q.front(); q.pop_front(); }
    else if (auto l = g_rand_last.find(fid); l != g_rand_last.end()) to = l->second;
    if (to < 0) { logf("[F%d] Random: its files asked for with no draw: Outfit 1's scene, as its preview", fid); return; }
    argv[4] = arg_i32(to);
    g_rand_loaded[fid].push_back(to);
    if (wjournal::on()) wjournal::log("RANDOM_LOAD map=%p F%d c%d -> c%d", (void*)map, fid, cos, to);
}
// The game unloads a fighter's files: Random's number unloads what was loaded in its place (an unload of the drawn outfit's own
// number takes it off that list)
void rand_on_unload(int fid, void** argv) {
    auto it = g_rand_loaded.find(fid);
    if (it == g_rand_loaded.end() || it->second.empty()) return;
    const int cos = arg_int(argv[4]);
    auto& v = it->second;
    if (is_random(fid, cos)) {
        const int to = v.front();
        v.pop_front();
        argv[4] = arg_i32(to);
        if (wjournal::on()) wjournal::log("RANDOM_UNLOAD F%d c%d -> c%d", fid, cos, to);
    } else if (auto at = std::find(v.begin(), v.end(), cos); at != v.end()) {
        v.erase(at);
    }
}


// ---- Random on a select screen (Arcade, Training, Versus, Team Battle): the draw where the screen loads its fighters ----
// The local modes load a fighter's files on the character select, as its cursor shows them (app.menu.SelectedFighterCtrl:
// SetFighterSetting(no, fid, costume, color) feeds the player's LoadCtrl, which loads that outfit), and the battle builds
// from those files: no requestNotManagedFighterAssetLoad comes before setupFighterAsset (Training, read in game 17/11:
// "requests so far 0"), so the draw of rand_on_load never ran there and the game built the Random outfit itself: Outfit 1's
// copy in colour 1 (a tester's report, 17/11: "Random always results in C1"). Writing the draw into the description later
// fails both ways (tried 17/11): at setupFighterAsset the drawn outfit's files are not there (the fighter is not built), at
// the select's end the load waits for ever. So the draw is made here, when the cursor lands on Random: the screen loads the
// drawn outfit (its preview shows it: Wael's choice, 17/11), and the description the select writes gets the same draw
// (post_select_desc). Another outfit of that fighter, then Random again: a new draw. The draw is made on a copy of the fighter's
// rounds (a landing never confirmed uses nothing up: 22/11, four draws in one visit of F28's, none worn) and given in them when
// the battle wears it; a second player on the same fighter draws on the first one's copy (neither outfit-and-colour twice).

// A landing on Random of select player `no` on fighter `fid`: a draw on a copy of its rounds, the other players' draws of that
// fighter not worn yet given in the copy first (and their colours of the same outfit left out)
rnd::Draw rand_sel_draw(int no, int fid) {
    rnd::Fighter copy = g_rand[fid];
    std::vector<const SelDraw*> others;
    for (auto& [k, s] : g_sel_draw)
        if (s.fid == fid && k.first != no && !s.given) others.push_back(&s);
    std::sort(others.begin(), others.end(), [](const SelDraw* a, const SelDraw* b) { return a->seq < b->seq; });
    for (const SelDraw* s : others) rnd::give_draw(copy, s->d);
    return rand_draw_on(copy, fid, "picked on a select screen: the screen loads it, given in the rounds once a battle wears it",
                        [&](int cos, int col) {
                            for (const SelDraw* s : others)
                                if (s->d.costume == cos && rnd::worn_colour(s->d.color) == rnd::worn_colour(col)) return false;
                            return true;
                        });
}

int pre_sel_setting(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (g_closing.load(std::memory_order_relaxed) || argc < 6 || g_random_no.empty()) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    try {
        const int no = arg_int(argv[2]), fid = arg_int(argv[3]), cos = arg_int(argv[4]);
        std::lock_guard lk(g_alias_mx);
        g_sel_fighter[no] = fid;
        const auto key = std::make_pair(no, fid);
        if (online_now() || !is_random(fid, cos)) { g_sel_draw.erase(key); return REFRAMEWORK_HOOK_CALL_ORIGINAL; }
        // the screen calls this on many frames (every frame while a choice is confirmed, seen 17/11): one draw per landing
        // on Random, kept while the cursor stays there (a new draw each call made the screen load again and again)
        auto had = g_sel_draw.find(key);
        rnd::Draw d;
        if (had != g_sel_draw.end()) d = had->second.d;
        else {
            d = rand_sel_draw(no, fid);
            if (!d.valid()) return REFRAMEWORK_HOOK_CALL_ORIGINAL;   // (logged: the screen loads Random's own outfit, Outfit 1's copy)
            g_sel_draw[key] = SelDraw{ no, fid, d, ++g_sel_seq, false, -1 };
        }
        argv[4] = arg_i32(d.costume);
        argv[5] = arg_i32(rnd::worn_colour(d.color));
        if (wjournal::on()) wjournal::log("RANDOM_SELECT no=%d F%d c%d -> c%d/%d", no, fid, cos, d.costume, d.color);
    } catch (...) {}
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
// The draw of the fighter select player `no` set last, if it is one (under g_alias_mx)
const SelDraw* sel_draw_of(int no) {
    auto f = g_sel_fighter.find(no);
    if (f == g_sel_fighter.end()) return nullptr;
    auto it = g_sel_draw.find({ no, f->second });
    return it != g_sel_draw.end() ? &it->second : nullptr;
}
// The Color row moved while the outfit is Random (one colour, "Random"): the screen keeps the drawn colour
int pre_sel_colour(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (g_closing.load(std::memory_order_relaxed) || argc < 4) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    try {
        std::lock_guard lk(g_alias_mx);
        if (const SelDraw* s = sel_draw_of(arg_int(argv[2]))) argv[3] = arg_i32(rnd::worn_colour(s->d.color));
    } catch (...) {}
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
// The choice confirmed, the screen dresses its model again with SelectedFighterCtrl.GetColorIndex(TeamNum), which reads the
// Color row: "Random", the game's colour 1 (seen 17/11: the drawn outfit went back to colour 1 when both players had
// confirmed, the VS screen right). A player whose screen loaded a draw gets the drawn colour.
thread_local int tl_colour_team = -1;
int pre_sel_colour_index(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    tl_colour_team = argc >= 3 ? arg_int(argv[2]) : -1;
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
void post_sel_colour_index(void** ret_val, REFrameworkTypeDefinitionHandle, unsigned long long) {
    const int team = tl_colour_team;
    tl_colour_team = -1;
    if (team < 0 || !ret_val || g_closing.load(std::memory_order_relaxed)) return;
    try {
        std::lock_guard lk(g_alias_mx);
        const SelDraw* s = sel_draw_of(team);
        if (!s) return;
        const int was = static_cast<int>(reinterpret_cast<uintptr_t>(*ret_val) & 0xFFFFFFFFu);
        const int col = rnd::worn_colour(s->d.color);
        if (was == col) return;
        *ret_val = reinterpret_cast<void*>(static_cast<uintptr_t>(static_cast<uint32_t>(col)));
        static int s_logged = 0;
        if (s_logged++ < 20) logf("[F%d] Random: the select's colour of P%d is the draw's: %d (the row gave %d)", s->fid, team + 1, col, was);
    } catch (...) {}
}
// The select wrote the battle's description (bBattleFighterSelectFlow.setupFighterDesc, Arcade's setupBattleDesc): the entries
// of the last battle are over; a fighter in the Random outfit whose player's screen loaded a draw wears that draw (the files
// loaded are the drawn outfit's), given in its rounds now, its colour drawn again when another fighter of this battle wears the
// same fighter, outfit and colour (the game's rule: no mirror in one colour; GetColorIndex follows); then the select's Random
// colours (rand_dress_desc). The later requests of the battle (rand_on_load), if any come, find it done.
void post_select_desc(void**, REFrameworkTypeDefinitionHandle, unsigned long long) {
    if (g_closing.load(std::memory_order_relaxed)) return;
    try {
        std::lock_guard lk(g_alias_mx);
        Obj* desc = battle_desc();
        bool net = false;
        if (!desc) { logf("costumes: Random: a select screen wrote a battle's description, not found: no draw written in it"); return; }
        if (get_bool(desc, "IsNetwork", net) && net) return;   // (online: the alias and rand_bind)
        rand_clear_worn("a battle described by a select screen");
        struct One { Obj* f; int fid, cos, col, team; SelDraw* s; };
        std::vector<One> v;
        Obj* teams = get_obj(desc, "Teams");
        for (int t = 0, nt = list_count(teams); t < nt; ++t) {
            Obj* fs = get_obj(list_item(teams, t), "Fighters");
            for (int i = 0, nf = list_count(fs); i < nf; ++i) {
                Obj* f = list_item(fs, i);
                int32_t fid = 0, cos = -1, col = 0;
                if (!f || !get_i32(f, "FighterId", fid) || !get_i32(f, "Costume", cos)) continue;
                get_i32(f, "Color", col);
                v.push_back({ f, fid, cos, col, t, nullptr });
            }
        }
        // each fighter in the Random outfit: its player's draw (player number = team), else the draw of a player whose screen set
        // that fighter (Team Battle), each draw once
        std::set<const SelDraw*> used;
        for (One& o : v) {
            if (!is_random(o.fid, o.cos)) continue;
            auto it = g_sel_draw.find({ o.team, o.fid });
            SelDraw* s = it != g_sel_draw.end() && !used.count(&it->second) ? &it->second : nullptr;
            for (auto p = g_sel_draw.begin(); !s && p != g_sel_draw.end(); ++p)
                if (p->second.fid == o.fid && !used.count(&p->second)) s = &p->second;
            if (!s) {
                logf("[F%d] Random: P%d is in the Random outfit with no draw of its select screen: Outfit 1's copy, as its preview", o.fid, o.team + 1);
                continue;
            }
            used.insert(s);
            o.s = s;
            o.cos = s->d.costume;
            o.col = rnd::worn_colour(s->d.color);
        }
        auto worn = [](int col) { return col == kColourModP2 ? rnd::kEntryCarrier : col; };
        for (One& o : v) {
            if (!o.s) continue;
            SelDraw& s = *o.s;
            // another fighter of this battle in the same fighter, outfit and colour (as worn): this one's colour drawn again
            auto taken = [&](int col) {
                for (const One& g : v)
                    if (&g != &o && g.fid == o.fid && g.cos == o.cos && worn(g.col) == rnd::worn_colour(col)) return true;
                return false;
            };
            if (!s.given) {
                if (taken(s.d.color)) {
                    const int was = s.d.color;
                    rnd::give(g_rand[o.fid].outfits, s.d.costume);
                    s.d.color = rand_draw_colour(o.fid, s.d.costume, [&](int col) { return !taken(col); },
                                                 "picked on a select screen: another fighter of this battle wears the colour drawn");
                    logf("[F%d] Random: P%d's %s colour drawn again (%s was another fighter's of this battle)", o.fid, o.team + 1,
                         rand_name(o.fid, s.d.costume).c_str(), rand_colour_name(o.fid, s.d.costume, was).c_str());
                } else rnd::give_draw(g_rand[o.fid], s.d);
                s.given = true;
                s.team = o.team;
                g_rand_dirty = true;
            }
            o.col = rnd::worn_colour(s.d.color);
            set_i32(o.f, "Costume", s.d.costume);
            set_i32(o.f, "Color", o.col);
            g_rand_done.insert(o.f);
            g_rand_last[o.fid] = s.d.costume;
            rand_wear_entry(o.team + 1, o.fid, s.d.costume, s.d.color, "picked on a select screen: this battle");
            logf("[F%d] Random: P%d wears %s %s (drawn when the select screen loaded it)", o.fid, o.team + 1, rand_name(o.fid, s.d.costume).c_str(),
                 rand_colour_name(o.fid, s.d.costume, s.d.color).c_str());
        }
        // the select's Random colours (the Color Mod's Random value on a side): drawn for this battle now, the mirror's left out
        rand_dress_desc(desc, true);
        // (the draws are kept until the next character select: the screen sets its colours once more when both players have
        // confirmed, seen 17/11: the preview went back to colour 1 for a moment when the draw was forgotten here)
    } catch (...) { logf("costumes: EXCEPTION at a select screen's battle description (Random)"); }
}

// ---- the network decision where a battle is set up from the save (Wael 24/11/2026: "quoi qu'il arrive") ----
// The save normally holds the decision already (safety_net, every fighter profile). A battle whose description the game built from
// a save that did not (a choice made by a path the plugin does not see: a tester's v1.28.0 log, a Battle Hub CPU battle that
// loaded "F13 c6", 6 being a slot's own number, "1 of the player's, 0 in a slot": nothing aliased) gets it here: the player's
// fighter holding a slot number, or an outfit / colour the account does not really own, takes it as the intent
// (carrier::real_choice), the description gets what the network may hold, the alias wears the real choice, and the tick fixes
// the save itself (g_save_check: safety_net). Under g_alias_mx.
std::atomic<bool> g_save_check{false};
bool desc_to_net(const DescInfo& d, DescFighter& f, const char* where) {
    if (!f.ours || d.picked || g_menu_open || rand_intent(f.fid)) return false;   // (Random: the save holds its draw or the carrier)
    const int col = f.color == kColourModP2 ? rnd::kEntryCarrier : f.color;
    const bool outfit_ok = outfit_sendable(f.fid, f.cos), colour_ok = outfit_ok && colour_sendable(f.fid, f.cos, col);
    if (outfit_ok && colour_ok) return false;
    const Intent& in = g_intent[f.fid];
    const carrier::Choice ch = carrier::real_choice(f.cos, col, in.slot, in.color, outfit_ok, colour_ok);
    const carrier::Pick p = pick_for(f.fid, ch.costume, ch.colour);
    const carrier::Kept k = carrier::intent_of(p);
    set_intent_slot(f.fid, k.slot, where);
    set_intent_color(f.fid, k.color, where);
    log_pick(f.fid, where, f.cos, col, p);
    if (p.net_cos != f.cos) set_i32(f.fd, "Costume", p.net_cos);
    if (p.net_col != col) set_i32(f.fd, "Color", p.net_col);
    if (wjournal::on()) wjournal::log("ALIAS_NET fd=%p F%d c%d/%d -> c%d/%d", (void*)f.fd, f.fid, f.cos, f.color, p.net_cos, p.net_col);
    f.cos = p.net_cos;
    if (p.net_col != col) f.color = p.net_col;
    g_save_check = true;
    return true;
}
// A request of the game's for files of `fid` in outfit `cos` the network may not hold (a slot's number, an outfit the account does
// not really own): the player's fighter holds it when the description says so. Online the network got it already (sent before
// the plugin's decision reached the save: one line per match), offline the game wears it as it is in this battle; either way the
// save gets the decision at the next tick (g_save_check). Under g_alias_mx.
std::set<std::pair<int, int>> g_raw_told;   // (fighter, outfit) told for this batch of requests
void raw_request(Obj* map, int fid, int cos) {
    // the description request_desc gives, read without its side effects (a reload's dropped, the room's training area decided):
    // the carrier's requests own those
    Obj* own = map ? get_obj(map, "m_desc") : nullptr;
    if (!alive(own)) own = battle_desc();
    Obj* desc = g_reload_desc && map == g_reload_map && alive(g_reload_desc) ? g_reload_desc : own;
    DescInfo d;
    if (!read_desc(desc, d, false) || d.picked) return;
    for (auto& f : d.f) {
        if (f.fid != fid || f.cos != cos || !f.ours) continue;
        g_save_check = true;
        if (!g_raw_told.insert({ fid, cos }).second) return;
        logf("[F%d] the %s description holds %s for the player's fighter (game mode %d): %s; the save gets the decision now", fid,
             d.net ? "online battle's" : "battle's", pick_text(fid, cos, f.color).c_str(), d.mode,
             d.net ? "the network got it before the plugin could replace it" : "worn as it is in this battle");
        return;
    }
}

int pre_asset_load(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (g_closing.load(std::memory_order_relaxed) || g_in_request || argc < 6) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    g_fighter_requests.fetch_add(1, std::memory_order_relaxed);
    g_load_map.store(reinterpret_cast<Obj*>(argv[1]), std::memory_order_relaxed);
    g_load_desc.store(nullptr, std::memory_order_relaxed);
    post(EV_FIGHTER_LOAD);
    if (!g_random_no.empty() || colormod::battle_ok())         // (a Random colour needs no Random outfit)
        try { std::lock_guard lk(g_alias_mx); rand_on_load(reinterpret_cast<Obj*>(argv[1]), arg_int(argv[2]), argv); } catch (...) {}
    const int fid = arg_int(argv[2]), cos = arg_int(argv[4]);
    auto it = g_f.find(fid);
    bool carries = false;
    try { std::lock_guard lk(g_alias_mx); carries = stands_in(fid, cos); } catch (...) {}
    if (carries)
        try { tell_thread(); std::lock_guard lk(g_alias_mx); on_carrier_load(reinterpret_cast<Obj*>(argv[1]), fid, cos, arg_int(argv[3]), arg_int(argv[5])); }
        catch (...) { g_in_request = false; to_outfit1(fid, "an exception"); }
    else if (it != g_f.end() && cos > 0)   // (the decision reads the carriers' colours: under the lock, as the tick writes them)
        try {
            std::lock_guard lk(g_alias_mx);
            if (is_mod_slot(fid, cos) || alias_game(fid, cos)) raw_request(reinterpret_cast<Obj*>(argv[1]), fid, cos);
        } catch (...) {}
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}

int pre_asset_unload(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (g_closing.load(std::memory_order_relaxed) || g_in_request || argc < 6) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    if (!g_random_no.empty())
        try { std::lock_guard lk(g_alias_mx); rand_on_unload(arg_int(argv[2]), argv); } catch (...) {}
    const int fid = arg_int(argv[2]), cos = arg_int(argv[4]);
    try {
        std::lock_guard lk(g_alias_mx);
        if (auto h = g_held.find({ fid, cos }); h != g_held.end()) on_carrier_unload(reinterpret_cast<Obj*>(argv[1]), fid, cos);
    } catch (...) { g_in_request = false; }
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}

// The game asks for the files of `fid`'s carrier as managed files (online, 22/10): the slot's are asked for the same
// way, once per fighter of the player's that will wear it in this batch (the slot's intent alone is enough: online the
// network may hold another outfit than the carrier, see wears_slot)
void on_carrier_managed(Obj* map, int fid, int cls, int n) {
    DescInfo d;
    if (!read_desc(request_desc(map), d, true)) return;
    rand_bind(fid, d);                                   // Random: the set against this opponent
    const int slot = wanted_slot(fid, &d);
    int need = 0;
    for (auto& f : d.f) if (f.fid == fid && wears_slot(d, f, slot)) ++need;
    if (!need) { alias_line(fid, d.picked ? "picked on a select screen" : !slot ? "no slot" : "not the player's", d); return; }
    if (d.net && g_rs_mode != resend::Mode::Off) g_others_played.insert(fid);
    int& have = g_mbatch[fid];
    if (have >= need) return;
    g_in_request = true;
    auto r = call(m_req_managed, map, { arg_i32(fid), arg_i32(cls), arg_i32(slot), arg_i32(n) });
    g_in_request = false;
    if (wjournal::on()) wjournal::log("ALIAS_LOAD_MANAGED map=%p F%d v%d cls=%d n=%d ok=%d", (void*)map, fid, slot, cls, n, r.exception_thrown ? 0 : 1);
    if (r.exception_thrown) { logf("[F%d] alias: the slot's files could not be asked for: no alias", fid); to_outfit1(fid, "the files could not be asked for"); return; }
    ++have;
    g_mlive[fid] = slot;
    for (auto& f : d.f)
        if (f.fid == fid && wears_slot(d, f, slot)) {
            if (f.cos != carrier_of(fid))
                logf("[F%d] alias: the network holds %s for the player's fighter, not %s: the slot is worn over it", fid,
                     ownership::outfit_label(f.cos).c_str(), carrier_name(fid).c_str());
            dress_drawn(d, f, slot);
        }
    alias_line(fid, ("slot v" + std::to_string(slot)).c_str(), d);
    logf("[F%d] alias: slot v%02d's files asked for (managed) next to %s's", fid, slot, carrier_name(fid).c_str());
}

int pre_managed_load(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (g_closing.load(std::memory_order_relaxed) || g_in_request || argc < 6) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    g_fighter_requests.fetch_add(1, std::memory_order_relaxed);
    g_load_map.store(reinterpret_cast<Obj*>(argv[1]), std::memory_order_relaxed);
    g_load_desc.store(nullptr, std::memory_order_relaxed);
    post(EV_FIGHTER_LOAD);
    const int fid = arg_int(argv[2]), cos = arg_int(argv[4]);
    try {
        std::lock_guard lk(g_alias_mx);
        // A batch whose fighters were never built (the match given up during its loading: an opponent who left) is over after 20 s
        // without a managed request, as an offline batch is (rand_batch): the next match asks for its own files and takes its own
        // set, never the files of a flow map that ended
        const ULONGLONG now = GetTickCount64();
        if (g_mbatch_open && now - g_mbatch_at > 20000) {
            logf("costumes: alias, the last batch of managed requests built no fighters (%llu s ago): over, this one is a new match",
                 (now - g_mbatch_at) / 1000);
            g_mbatch_open = false;
            g_mbatch.clear();
            g_rand_batch.clear();
            g_rand_cbatch.clear();
            g_rs_batch.clear();
        }
        g_mbatch_at = now;
        if (!g_mbatch_open) {
            g_mbatch_open = true;
            for (auto& [f, s] : g_mlive) logf("[F%d] alias: slot v%02d's managed files are the last match's: no longer counted", f, s);
            g_mlive.clear();
            g_raw_told.clear();
            rand_clear_worn("a new match's fighters asked for");
            g_rs.set_begins();   // (also while it is off: it can be turned on during the match. Its end not watched: nothing is asked until one that is watched ends)
        }
        if (g_rs_mode != resend::Mode::Off && g_rs_book.any() && !g_rs_batch.count(fid)) {
            DescInfo d;
            if (read_desc(request_desc(reinterpret_cast<Obj*>(argv[1])), d, true)) resend_judge(fid, d);
        }
        // Battle Settings' Random colour: the set against this opponent
        if (rand_colour_of(fid) && !rand_intent(fid) && !g_rand_cbatch.count(fid)) {
            DescInfo d;
            if (read_desc(request_desc(reinterpret_cast<Obj*>(argv[1])), d, true)) rand_bind_colour(fid, d);
        }
    } catch (...) {}
    auto it = g_f.find(fid);
    if (it != g_f.end() && it->second.carrier >= 0)
        try {
            tell_thread();
            std::lock_guard lk(g_alias_mx);
            if (cos == it->second.carrier || wanted_slot(fid) || rand_intent(fid))
                on_carrier_managed(reinterpret_cast<Obj*>(argv[1]), fid, arg_int(argv[3]), arg_int(argv[5]));
            else if (is_mod_slot(fid, cos) || alias_game(fid, cos))
                raw_request(reinterpret_cast<Obj*>(argv[1]), fid, cos);
        } catch (...) { g_in_request = false; to_outfit1(fid, "an exception"); }
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}

// ---- V-Rival: the outfit chosen for the match (vrival_logic.hpp; Wael 19/12/2026: a mod outfit chosen in V-Rival's own popup
// ended the match with an error, one chosen in Battle Settings did not show there) ----
// The parameters of a CPU battle (app.battle.CabinetCpuBattleFlowMapParam: V-Rival, a cabinet's CPU): the player's fighter there
struct CpuParams { Obj* o = nullptr; int32_t fid = -1, cos = -1, col = 0; bool random = false; };
bool cpu_params(Obj* map, CpuParams& p) {
    p = CpuParams{};
    Method* m = alive(map) ? method_of(map->get_type_definition(), "get_BattleParam", 0) : nullptr;
    p.o = m ? call_obj(m, map) : nullptr;                // (the exam's flow map has none)
    if (!alive(p.o) || !get_i32(p.o, "SelfFighterID", p.fid) || !get_i32(p.o, "SelfCostume", p.cos) || !get_i32(p.o, "SelfColor", p.col)) return false;
    get_bool(p.o, "SelfRandomIconView", p.random);       // the character drawn by V-Rival: no outfit was chosen for it
    return true;
}
void set_params(const CpuParams& p, const carrier::Choice& c) {
    if (p.cos != c.costume) set_i32(p.o, "SelfCostume", c.costume);
    if (p.col != c.colour) set_i32(p.o, "SelfColor", c.colour);
    if (wjournal::on()) wjournal::log("VRIVAL_PARAMS prm=%p F%d c%d/%d -> c%d/%d", (void*)p.o, p.fid, p.cos, p.col, c.costume, c.colour);
}

struct VRival {
    Obj* map = nullptr;                // the flow map of the last V-Rival match loaded (its address only)
    int fid = -1;
    vrival::Worn worn;
    vrival::Memory mem;                // the choice its parameters stood for (a rematch, the menu after the match)
};
VRival g_vr;                           // under g_alias_mx
std::atomic<bool> g_vr_select{ false };    // V-Rival's select of the player's character entered last (not its opponent's)
constexpr int kVrSave = -1, kVrMatch = -2;
std::atomic<int> g_vr_from{ kVrSave };     // where the menu's outfit comes from (vrival::From): the character its popup was confirmed for, else one of these

// What the match wears on this PC and what the server may get, for outfit and colour `c` of `fid`
vrival::Worn vrival_worn(int fid, carrier::Choice c) {
    if (c.colour == kColourModP2) c.colour = rnd::kEntryCarrier;
    int value = c.colour;
    if (is_random(fid, c.costume)) {                     // a draw of its own for this match
        const rnd::Draw dr = rand_draw(fid, "chosen for a V-Rival match: this match");
        c = dr.valid() ? carrier::Choice{ dr.costume, rnd::worn_colour(dr.color) } : carrier::Choice{};
        value = dr.valid() ? dr.color : 0;
    } else if (const rnd::Draw* n = rand_colour_of(fid); n && n->costume == c.costume && rnd::worn_colour(n->color) == c.colour)
        value = n->color;                                // Battle Settings' Random colour left as it was
    const carrier::Pick p = pick_for(fid, c.costume, c.colour);
    vrival::Worn w = vrival::worn_of(p, p.worn_cos == c.costume ? value : p.worn_col);
    if (w.slot && !wearable(fid, w.slot)) w.slot = 0;
    logf("[F%d] V-Rival: %s: worn on this PC; the server gets %s (%s)", fid, pick_text(fid, w.slot ? w.slot : p.net_cos, p.worn_col).c_str(),
         pick_text(fid, p.net_cos, p.net_col).c_str(), p.why);
    return w;
}

// A V-Rival match loads: the outfit confirmed in its popup, the last match's (a rematch), else what Battle Settings shows (the
// popup not opened or left with Back, a stamp challenge, a drawn character: the save's). Its parameters (the request that starts the match reads them) and its
// description get what the network may hold, the alias wears the rest on this PC for this match; Battle Settings' choice is not
// touched. Any other CPU battle: nothing.
void vrival_load(Obj* map, DescInfo& d) {
    CpuParams p;
    DescFighter* mine = nullptr;
    if (d.mode == vrival::kGameMode && !d.net && cpu_params(map, p))
        for (auto& f : d.f) if (f.ours && f.fid == p.fid) { mine = &f; break; }
    const VRival last = std::exchange(g_vr, VRival{});
    if (!mine) {
        if (d.mode == vrival::kGameMode) logf("costumes: V-Rival: no fighter of the player's in this match, or its parameters are not as known");
        return;
    }
    const int from = g_vr_from.exchange(kVrMatch);
    const auto [c, why] = vrival::stands_for(from == p.fid && !p.random ? vrival::From::Popup : from == kVrMatch ? vrival::From::Match : vrival::From::Save,
                                             { p.cos, p.col }, settings_shows(p.fid, p.cos, p.col), last.fid == p.fid ? &last.mem : nullptr);
    logf("[F%d] V-Rival: a match in %s (%s)", p.fid, pick_text(p.fid, c.costume, c.colour).c_str(), why);
    const vrival::Worn w = vrival_worn(p.fid, c);
    set_params(p, w.net);
    if (mine->cos != w.net.costume) set_i32(mine->fd, "Costume", w.net.costume);
    mine->cos = w.net.costume;
    if ((mine->color == kColourModP2 ? rnd::kEntryCarrier : mine->color) != w.net.colour) {
        set_i32(mine->fd, "Color", w.net.colour);
        mine->color = w.net.colour;
    }
    g_vr = { map, p.fid, w, { c, w.net } };
    d.own = &g_vr.worn;
    d.own_fid = p.fid;
}

// The request that tells the server a V-Rival match starts (bBattleFlow.startSendRivalAiFightStart) is built from the same
// parameters right after this hook: the last check that they hold what the network may hold, and the log of what is sent
int pre_rival_start(int, void**, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (g_closing.load(std::memory_order_relaxed)) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    try {
        auto* fm = api().get_managed_singleton("app.bFlowManager");
        auto* fw = fm ? get_obj(fm, "m_flow_work") : nullptr;
        auto* map = fw ? get_obj(fw, "_FlowMap") : nullptr;
        std::lock_guard lk(g_alias_mx);
        CpuParams p;
        DescInfo d;
        if (!cpu_params(map, p) || !read_desc(get_obj(map, "m_desc"), d, false)) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
        if (std::none_of(d.f.begin(), d.f.end(), [&](const DescFighter& f) { return f.ours && f.fid == p.fid; })) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
        const bool ok = outfit_sendable(p.fid, p.cos) && colour_sendable(p.fid, p.cos, p.col);
        const carrier::Pick k = pick_for(p.fid, p.cos, p.col);
        if (!ok) set_params(p, { k.net_cos, k.net_col });
        logf("[F%d] V-Rival: the server is told the match starts in %s%s", p.fid, pick_text(p.fid, k.net_cos, k.net_col).c_str(),
             ok ? "" : (" (the parameters still held " + pick_text(p.fid, p.cos, p.col) + ")").c_str());
    } catch (...) { logf("costumes: EXCEPTION at the start of a V-Rival match"); }
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}

// V-Rival's menu is open (app.UIFlowRivalAiServerMenuTop): the outfit popup is one the game uses on many screens
bool vrival_menu_up() {
    auto* fm = api().get_managed_singleton("app.UIFlowManager");
    auto* hs = fm ? get_obj(fm, "_Handles") : nullptr;
    for (int i = 0, n = list_count(hs); i < n; ++i) {
        auto* h = list_item(hs, i);
        auto* prm = h ? get_obj(h, "<Param>k__BackingField") : nullptr;
        auto* td = prm ? prm->get_type_definition() : nullptr;
        if (td && td->get_full_name().find("UIFlowRivalAiServerMenuTop") != std::string::npos) return true;
    }
    return false;
}
int pre_vr_player(int, void**, REFrameworkTypeDefinitionHandle*, unsigned long long) { g_vr_select = true; return REFRAMEWORK_HOOK_CALL_ORIGINAL; }
int pre_vr_opponent(int, void**, REFrameworkTypeDefinitionHandle*, unsigned long long) { g_vr_select = false; return REFRAMEWORK_HOOK_CALL_ORIGINAL; }
// The menu takes the fighter and its outfit from the save (its battle page opened, a guest's event, a stamp challenge): a choice
// confirmed before no longer counts
int pre_vr_from_save(int, void**, REFrameworkTypeDefinitionHandle*, unsigned long long) { g_vr_from = kVrSave; return REFRAMEWORK_HOOK_CALL_ORIGINAL; }
// The menu opens: on the last match's parameters when it comes back from one
int pre_vr_open(int, void**, REFrameworkTypeDefinitionHandle*, unsigned long long) { g_vr_from = kVrMatch; g_vr_select = false; return REFRAMEWORK_HOOK_CALL_ORIGINAL; }
// The outfit popup ends (UIFlowGenericCharacterSetting.Param.WaitFlowOnEnd(flow, its Param)): its choice goes into the menu only
// when it was confirmed; left with Back, the menu keeps what it held
int pre_vr_popup_end(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (argc < 4 || !g_vr_select || g_closing.load(std::memory_order_relaxed)) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    try {
        auto* prm = reinterpret_cast<Obj*>(argv[3]);
        auto* td = alive(prm) ? prm->get_type_definition() : nullptr;
        if (!td || td->get_full_name() != "app.UIFlowCharacterDetailSetting.Param") return REFRAMEWORK_HOOK_CALL_ORIGINAL;
        bool decided = false;
        int32_t fid = -1;
        if (!get_bool(prm, "IsDecide", decided) || !get_i32(get_obj(prm, "MatchingFighterSetting"), "FighterId", fid))
            logf("costumes: V-Rival: how its outfit popup ended is not as known: Battle Settings' outfit is worn");
        else {
            if (decided) g_vr_from = fid & 0xFF;
            logf("[F%d] V-Rival: its outfit popup %s", fid & 0xFF, decided ? "confirmed" : "left with Back: the menu keeps the outfit it had");
        }
    } catch (...) { logf("costumes: EXCEPTION at the end of V-Rival's outfit popup"); }
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}

// What the outfit popup starts on, read from the save for the fighter it opens for (argument 1): in V-Rival's select of the
// player's character, what Battle Settings shows (the save holds what the network may hold)
thread_local int tl_cursor_fid = -1;
int pre_init_cursor(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    tl_cursor_fid = argc >= 3 ? arg_int(argv[2]) & 0xFF : -1;
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
void post_init_cursor(void** ret, REFrameworkTypeDefinitionHandle, unsigned long long) {
    const int fid = std::exchange(tl_cursor_fid, -1);
    if (g_closing.load(std::memory_order_relaxed) || fid < 0 || !g_vr_select || !ret) return;
    try {
        std::lock_guard lk(g_alias_mx);
        if (g_menu_open) return;
        if (!vrival_menu_up()) { g_vr_select = false; return; }
        auto* c = reinterpret_cast<Obj*>(*ret);
        int32_t cos = -1, col = 0;
        if (!alive(c) || !get_i32(c, "Costume", cos) || !get_i32(c, "Color", col)) {
            logf("[F%d] V-Rival: what its outfit popup starts on is not as known: left as the game gives it", fid);
            return;
        }
        const carrier::Choice w = settings_shows(fid, cos, col);
        if (w.costume != cos) set_i32(c, "Costume", w.costume);
        if (w.colour != col) set_i32(c, "Color", w.colour);
        logf("[F%d] V-Rival: its outfit popup starts on %s%s", fid, pick_text(fid, w.costume, w.colour).c_str(),
             w.costume != cos || w.colour != col ? (" (the save holds " + pick_text(fid, cos, col) + ")").c_str() : "");
    } catch (...) { logf("costumes: EXCEPTION at V-Rival's outfit popup"); }
}

// CpuBattleFlowMapBase.LoadBattleAsset (see "the CPU battles of the Battle Hub"): the slot's files next to the carrier's
void on_cpu_load(Obj* map) {
    g_content = {};                                      // the last CPU battle's files went with its flow map
    Obj* desc = map ? get_obj(map, "m_desc") : nullptr;
    if (!alive(desc)) desc = battle_desc();
    DescInfo d;
    // none of BattleFlowMap's requests runs here: the last battle's entries are over now (rand_batch's rule), and an entry
    // Battle Settings drew for Outfit 1 / DriveTech on colour 02 is asked for here (the slots' are, as they are dressed)
    rand_clear_worn("a CPU battle's fighters asked for");
    if (!read_desc(desc, d, true)) { logf("costumes: alias, a CPU battle's fighters asked for with no description: no slot"); return; }
    int mine = 0, worn = 0;
    std::string who;
    vrival_load(map, d);                                 // a V-Rival match: the outfit chosen for it
    for (auto& f : d.f) {
        who += (who.empty() ? "" : ", ") + std::string("F") + std::to_string(f.fid) + " c" + std::to_string(f.cos) + " pad " + std::to_string(f.pad) +
               " ctrl " + std::to_string(f.ctrl);
        mine += f.ours ? 1 : 0;
        // the files are asked for from FighterDesc.Costume right after this hook: the description holds what the network may hold
        // first (a slot number, an outfit or a colour the account does not really own: the intent, worn by the alias below)
        if (!d.is_own(f) && desc_to_net(d, f, "a CPU battle set up from the save")) {
            who += " -> c" + std::to_string(f.cos) + " (the decision)";
            // (its parameters too: the server is told from them)
            if (CpuParams p; cpu_params(map, p) && p.fid == f.fid)
                set_params(p, { f.cos, f.color == kColourModP2 ? rnd::kEntryCarrier : f.color });
        }
        const int slot = wanted_slot(f.fid, &d);
        if (!wears_slot(d, f, slot)) {
            if (d.is_own(f)) {
                if (rnd::is_entry(d.own->value)) rand_wear_entry(f.team + 1, f.fid, f.cos, d.own->value, "a V-Rival match");
            } else if (f.ours && f.color == rnd::kEntryCarrier)
                if (const rnd::Draw w = rand_settings_draw(f.fid); w.valid() && w.costume == f.cos && rnd::is_entry(w.color))
                    rand_wear_entry(f.team + 1, f.fid, f.cos, w.color, "a CPU battle: Battle Settings' draw");
            continue;
        }
        if (!dress_drawn(d, f, slot)) continue;
        Obj* paths = call_obj(m_scn_path_fd, nullptr, { arg_obj(f.fd), arg_bool(true) });
        const int n = paths ? list_count(paths) : 0;
        bool asked = false;
        if (n > 0) {
            g_in_request = true;
            auto r = call(m_req_assets, map, { arg_obj(paths), arg_bool(true), arg_i32(0), arg_bool(false), arg_bool(false), arg_bool(false) });
            g_in_request = false;
            asked = !r.exception_thrown;
        }
        if (wjournal::on()) wjournal::log("ALIAS_LOAD_CPU map=%p F%d v%d paths=%d ok=%d", (void*)map, f.fid, slot, n, asked ? 1 : 0);
        if (!asked) {
            logf("[F%d] alias: slot v%02d's files could not be asked of the CPU battle's flow map (%d paths): no alias", f.fid, slot, n);
            undress(f.fd, "its files could not be asked for");
            to_outfit1(f.fid, "the files could not be asked for");
            continue;
        }
        g_content.map = map;
        g_content.slots[f.fid] = slot;
        ++worn;
        logf("[F%d] alias: slot v%02d's files asked of the CPU battle's flow map (%d paths) next to %s's (game mode %d)", f.fid, slot, n,
             carrier_name(f.fid).c_str(), d.mode);
    }
    logf("costumes: alias, a CPU battle's fighters asked for (%s, game mode %d): %s; %d of the player's, %d in a slot or an outfit worn on "
         "this PC only", d.net ? "online" : "offline", d.mode, who.c_str(), mine, worn);
}
int pre_cpu_load(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (g_closing.load(std::memory_order_relaxed) || g_in_request || argc < 2) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    g_fighter_requests.fetch_add(1, std::memory_order_relaxed);
    g_load_map.store(reinterpret_cast<Obj*>(argv[1]), std::memory_order_relaxed);
    g_load_desc.store(nullptr, std::memory_order_relaxed);
    post(EV_FIGHTER_LOAD);
    try { tell_thread(); std::lock_guard lk(g_alias_mx); on_cpu_load(reinterpret_cast<Obj*>(argv[1])); }
    catch (...) { g_in_request = false; logf("costumes: EXCEPTION at a CPU battle's fighter files"); }
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}

// A reload of the fighters (a character or costume changed in the battle): its description, read by the loads it asks for
int pre_reload_setup(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (g_closing.load(std::memory_order_relaxed) || argc < 3) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    g_fighter_requests.fetch_add(1, std::memory_order_relaxed);
    std::lock_guard lk(g_alias_mx);
    g_reload_map = reinterpret_cast<Obj*>(argv[1]);
    g_reload_desc = reinterpret_cast<Obj*>(argv[2]);
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}

// The fighters are built from the description (argument 1): the player's fighter in its carrier gets the slot as its
// override when the slot's files are held, and only then (the slot's visual without its files is an invisible
// fighter); every other override of the plugin's is taken off
int pre_setup_fighters(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (g_closing.load(std::memory_order_relaxed) || argc < 3) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    g_load_desc.store(reinterpret_cast<Obj*>(argv[2]), std::memory_order_relaxed);
    post(EV_FIGHTER_LOAD);
    std::lock_guard lk(g_alias_mx);
    try {
        DescInfo d;
        std::set<Obj*> keep;
        Obj* const map = reinterpret_cast<Obj*>(argv[1]);
        if (g_content.map && g_content.map != map) g_content = {};   // another flow map's fighters: that CPU battle is over
        const bool read = read_desc(reinterpret_cast<Obj*>(argv[2]), d, false);
        if (read && g_vr.map == map && d.mode == vrival::kGameMode && !d.net) {   // the V-Rival match loaded last, or its rematch
            d.own = &g_vr.worn;
            d.own_fid = g_vr.fid;
        }
        g_built_mode.store(read ? d.mode : -1, std::memory_order_relaxed);
        g_built_net.store(read && d.net, std::memory_order_relaxed);
        g_built_requests.store(g_fighter_requests.load(std::memory_order_relaxed), std::memory_order_relaxed);
        if (read)
            for (auto& f : d.f) {
                const int slot = wanted_slot(f.fid, &d);
                if (!slot) {   // Outfit 1 / DriveTech in a colour from Color 3 on: that colour on this PC (no files to ask for)
                    if (const int c = colour_only(d, f); c >= 0 && dress(f, f.cos, c)) keep.insert(f.fd);
                    continue;
                }
                if (!wears_slot(d, f, slot)) continue;
                if (!slot_held_now(f.fid, slot, d.net, map) && !content_held(map, f.fid, slot)) {
                    logf("[F%d] alias: the slot's files were not asked for before the fighters were built: not aliased, %s worn (%s, game mode %d)",
                         f.fid, carrier_name(f.fid).c_str(), d.net ? "online" : "offline", d.mode);
                    continue;
                }
                if (dress_drawn(d, f, slot)) keep.insert(f.fd);
            }
        std::set<std::pair<int, int>> gone;   // fighter, the outfit it was dressed over
        for (auto it = g_dressed.begin(); it != g_dressed.end();) {
            auto cur = it++;
            if (!keep.count(cur->first)) { gone.insert({ cur->second.fid, cur->second.over }); undress(cur->first, "not the player's slot in these fighters", false); }
        }
        for (auto& [fid, over] : gone) declare_effective(fid, over);
    } catch (...) {   // nothing of ours is worn then: everybody in the outfit the match holds, its files are there
        logf("costumes: EXCEPTION as the fighters are built: every override taken off");
        for (int n = 0; !g_dressed.empty() && n < 16; ++n) {
            const int fid = g_dressed.begin()->second.fid;
            try { undress(g_dressed.begin()->first, "an exception as the fighters are built"); } catch (...) {}
            to_outfit1(fid, "an exception");
        }
    }
    g_reload_desc = nullptr;
    g_reload_map = nullptr;
    g_mbatch.clear();
    g_mbatch_open = false;
    g_rand_batch.clear();
    g_rand_cbatch.clear();
    g_rs_batch.clear();
    g_rand_pending.clear();
    g_rand_last.clear();
    g_rand_done.clear();
    g_rand_load_open = false;
    g_raw_told.clear();
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}


// ---- hooks: the fighter profile the game sends to the server (app.TemporarilyDataManager) ----
// While Battle Settings is open the save holds the slots (so the menu shows them). A character changed there sends
// the profile at once, from the save: the server got the slot's number for Mai and the Custom Room gave her Outfit 1
// (23/10, user log). Around the profile's building, sending and checking, the save holds the carriers (and a colour
// they have); the slots are put back after, for the menu.
struct Swapped { Obj* e; int fid, cos, col, held; };
thread_local int tl_profile_depth = 0;
std::vector<Swapped> g_swapped;         // under g_alias_mx
std::atomic<int> g_swapped_n{ 0 };      // its size, written under g_alias_mx: the post hook skips the lock when nothing is swapped

// The slots and colours the profile hooks took out of the save, put back (Battle Settings still open)
void put_back_swapped() {
    if (g_menu_open)
        for (auto& s : g_swapped)
            if (alive(s.e) && get_cos(s.e) == s.held) {
                set_i32(s.e, "MatchingFighterCostume", s.cos);
                set_i32(s.e, "MatchingFighterColor", s.col);
            }
    g_swapped.clear();
    g_swapped_n.store(0, std::memory_order_relaxed);
}

// Outside Battle Settings: the save of a character whose intent is Random holds its next draw when the profile is built (a draw
// made since the last screen that lists outfits: a set began online), so the profile sends it; the same for a Random colour
void rand_profile_outside_menu() {
    std::lock_guard lk(g_alias_mx);
    const bool outfit = std::any_of(g_intent.begin(), g_intent.end(), [](const auto& in) { return is_random(in.first, in.second.slot); });
    const bool colour = std::any_of(g_rand.begin(), g_rand.end(), [](const auto& r) { return r.second.next_colour.valid(); });
    if (!outfit && !colour) return;
    for (auto& [fid, e] : save_entries()) {
        if (rand_intent(fid)) rand_apply_save(fid, e, "the fighter profile is built: Random's next draw");
        else rand_colour_save(fid, e, "the fighter profile is built: the Random colour's next one");
    }
}

int pre_profile(int, void**, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (g_closing.load(std::memory_order_relaxed) || tl_profile_depth++ > 0) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    // which thread builds / sends the profile (the safety net runs here since 1.49.0): logged once, against the game thread's
    static std::atomic<bool> told_thread{false};
    if (!told_thread.exchange(true))
        logf("costumes: fighter profile hook on thread %lu (LateUpdateBehavior: %lu)", GetCurrentThreadId(), g_game_thread.load());
    if (!g_menu_open) {
        // a save that still holds a slot number, an outfit or a colour the network must not see (a close not seen, a path of the
        // game's own, the first start after an update): the safety net's rule first, then Random's. Also before the carriers are
        // decided (Wael 24/11/2026: never the save's value): the decision is then the carrier Outfit 1 in Color 1.
        try { safety_net(); } catch (...) {}
        try { rand_profile_outside_menu(); } catch (...) {}
        return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    }
    try {
        std::lock_guard lk(g_alias_mx);
        int n = 0;
        for (auto& [fid, e] : save_entries()) {
            const int v = get_cos(e), c = get_col(e);
            int held = v, hcol = c;
            if (is_random(fid, v)) {
                // Random: its next draw (made now when there is none: the profile the menu sends must hold it), an outfit the
                // network may hold in its colour (the decision's), else the carrier
                rand_ensure_next(fid, "Random chosen: its next draw");
                const rnd::Draw rd = rand_save_draw(fid);
                held = rd.valid() ? rd.costume : save_cos_of(fid);
                hcol = rd.valid() ? net_col_of(fid, rd.costume, rd.color) : net_colour_of(fid, c);
            } else if (c == rnd::kEntryCarrier && colormod::fighter_random(fid) == v && outfit_sendable(fid, v)) {
                // a game outfit the network holds, on the Color Mod's Random value (colour 02, its Fighter Settings choice for that
                // fighter): the profile sends the next colour (made now when there is none), the menu gets 02 back after
                rand_ensure_next_colour(fid, v, "Random colour chosen: its next colour");
                hcol = net_col_of(fid, v, rnd::worn_colour(g_rand[fid].next_colour.color));
            } else {
                // everything else through the decision: a slot, an outfit or a colour the account does not really own (an outfit
                // nobody knows included) go as the carrier / Color 1, the menu gets the real choice back after
                const carrier::Pick p = pick_for(fid, v, c);
                held = p.net_cos;
                hcol = p.net_col;
                log_pick(fid, "a fighter profile while Battle Settings is open", v, c, p);
            }
            if (held == v && hcol == c) continue;
            g_swapped.push_back({ e, fid, v, c, held });
            ++n;
            g_swapped_n.store(static_cast<int>(g_swapped.size()), std::memory_order_relaxed);
            set_i32(e, "MatchingFighterCostume", held);
            set_i32(e, "MatchingFighterColor", hcol);
        }
        static int told = 0;
        if (n && told++ < 20)
            logf("costumes: the fighter profile is read while Battle Settings is open: %d save entr%s hold what the network may hold "
                 "for it", n, n == 1 ? "y" : "ies");
    } catch (...) {}
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
// ---- the fighter profile asked for again between sets: the game's own upload, called by us (profile_resend_logic.hpp) ----
// app.TemporarilyDataManager.UploadData(success, error, the Custom Room's answer, the Battle Hub's): what Battle Settings calls when
// it closes. It builds the profile (CreatePostFighterProfileBody, our hook above puts in what the network may hold), posts it, and once
// the server took it tells the Custom Room or the Battle Hub the player is in. The game itself leaves the last two answers out when a
// rental character expires. We give four empty callbacks: the game's code runs each target a callback has, and these have none.
// (Until 30/12/2026 this asked app.FighterProfileSyncManager.RequestUpdateFighterProfile, which posts the avatar's parameters and the
// play time, no outfit: PostFighterProfileParameterSetIn.)
constexpr const char* kRsManager = "app.TemporarilyDataManager";
Method* g_rs_upload = nullptr;          // UploadData, null: not the one method known (upload_shape)
Obj* g_rs_none[4] = {};                 // an empty callback for each of its four, held for the session; null: could not be made

// The methods (game thread, once), when it is first on
void resend_find() {
    static bool done = false;
    if (done) return;
    done = true;
    auto* td = api().tdb()->find_type(kRsManager);
    Method* found = nullptr;
    int n = 0;
    if (td) for (auto* m : td->get_methods()) if (m && m->get_name() && !std::strcmp(m->get_name(), "UploadData")) { found = m; ++n; }
    std::vector<std::string> params;
    std::string ret, sig;
    if (n == 1) {
        if (found->get_num_params() > 0)
            for (auto& p : found->get_params()) { auto* t = reinterpret_cast<TD*>(p.t); params.push_back(t ? t->get_full_name() : std::string()); }
        if (auto* r = found->get_return_type()) ret = r->get_full_name();
        for (auto& x : params) sig += (sig.empty() ? "" : ", ") + x;
        if (resend::upload_shape(found->is_static(), params, ret)) g_rs_upload = found;
    }
    logf("profile: asked for again between sets: %s; UploadData x%d %s(%s): %s", g_rs_mode == resend::Mode::Log ? "log only" : "on", n,
         ret.c_str(), sig.c_str(), g_rs_upload ? "known" : "not the one known, never called");
}
// A callback without a target: the game reads the number of targets at +10h (test eax, eax; je: its code of 17/12/2026), the targets
// behind it, so 0 does nothing. A delegate's size depends on its targets, and the one the framework makes may end at +10h: its header
// (the type) is copied to memory of our own, all zeros behind it. Never freed: the game only counts its references, from a high number on.
// Made once. False: not made, nothing is asked.
struct alignas(16) EmptyCallback { uint8_t b[0x40]; };
EmptyCallback g_rs_empty[4] = {};
bool resend_callbacks() {
    static int state = 0;               // 0 not tried, 1 made, 2 not
    if (state) return state == 1;
    state = 2;
    if (!g_rs_upload) return false;
    auto params = g_rs_upload->get_params();
    std::string how;
    for (size_t i = 0; i < 4 && i < params.size(); ++i) {
        const char* from = "its own type";
        Obj* o = nullptr;
        if (auto* t = reinterpret_cast<TD*>(params[i].t)) o = t->create_instance(0);
        if (!o) { from = "System.Action"; if (auto* t = api().tdb()->find_type("System.Action")) o = t->create_instance(0); }
        if (o) o->add_ref();                                     // (kept: freeing it would read its targets)
        Obj* mine = nullptr;
        if (alive(o)) {
            std::memcpy(g_rs_empty[i].b, o, 0x10);
            const int32_t many = 0x20000000;
            std::memcpy(g_rs_empty[i].b + 8, &many, sizeof many);
            mine = reinterpret_cast<Obj*>(g_rs_empty[i].b);
        }
        const bool ok = alive(mine) && mine->get_type_definition() == o->get_type_definition();
        how += (how.empty() ? "" : ", ") + std::string(!o ? "NOT made" : ok ? from : "NOT usable");
        if (!ok) { logf("profile: empty callbacks for the upload: %s: nothing is asked in this session", how.c_str()); return false; }
        g_rs_none[i] = mine;
    }
    logf("profile: empty callbacks for the upload: %s", how.c_str());
    state = 1;
    return true;
}
// What the save sends for each character now
resend::Save save_sends() {
    resend::Save s;
    for (auto& [fid, e] : save_entries()) s[fid] = { get_cos(e), get_col(e) };
    return s;
}
std::string resend_text(const std::vector<int>& due, const resend::Save& now) {
    std::string t;
    for (int fid : due) {
        const auto w = now.find(fid);
        if (w != now.end()) t += (t.empty() ? "F" : ", F") + std::to_string(fid) + " " + ownership::outfit_label(w->second.cos) + " colour " + std::to_string(w->second.col);
    }
    return t;
}
// A profile left (under g_alias_mx)
void resend_sent(const char* how) {
    g_rs_sent_at = GetTickCount64();
    const bool ours = g_rs.went_out();
    static int told = 0;
    if (ours || told++ < 20) logf("profile: the fighter profile is sent (%s)%s%s", how, ours ? ": the one asked for again" : "",
                                       ours && g_rs.stopped() ? ", too late: not asked again in this session" : "");
}
int pre_profile_upload(int argc, void** argv, REFrameworkTypeDefinitionHandle* tys, unsigned long long ret) {
    if (!g_closing.load(std::memory_order_relaxed) && g_rs_mode != resend::Mode::Off)
        try { std::lock_guard lk(g_alias_mx); if (g_rs_book.going_out(GetTickCount64())) resend_sent("UploadData"); } catch (...) {}
    return pre_profile(argc, argv, tys, ret);
}
// CreatePostFighterProfileBody: the profile is built from the save as the hook above left it
int pre_profile_build(int argc, void** argv, REFrameworkTypeDefinitionHandle* tys, unsigned long long ret) {
    const int r = pre_profile(argc, argv, tys, ret);
    if (g_closing.load(std::memory_order_relaxed) || g_rs_mode == resend::Mode::Off) return r;
    try {
        std::lock_guard lk(g_alias_mx);
        const resend::Save now = save_sends();
        if (now.empty()) return r;
        const std::string what = resend_text(g_rs_book.due(now), now);
        static int told = 0;
        if (g_rs.waiting() || told++ < 20)
            logf("profile: the game builds the fighter profile: %s", what.empty() ? "nothing new since the last one sent" : ("new since the last one sent: " + what).c_str());
        if (g_rs_book.built(now, GetTickCount64())) resend_sent("built by the call that sends it");
    } catch (...) {}
    return r;
}
// onEnd(Index, Index, FlowMap.eID) of an online match's flow map: the set is over, its rematches too
int pre_online_end(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (g_closing.load(std::memory_order_relaxed) || argc < 2 || !argv[1]) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    try { if (resend_watched(reinterpret_cast<Obj*>(argv[1]))) {
        { std::lock_guard lk(g_alias_mx); g_rs.set_over(GetTickCount64()); g_others_over = true; }   // (here, not at the event: the next set may begin before it)
        post(EV_SET_OVER);
    } } catch (...) {}
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
// "Outfit Others See" on Random: the characters whose slot was worn in the set that ended get another outfit for the next one, in the
// save at once (safety_net, carrier::stale); resend_tick sends it. Not while Battle Settings is open or the next set runs already: at the
// first tick after that.
void others_next() {
    std::lock_guard lk(g_alias_mx);
    if (!g_others_over || g_menu_open || g_rs.in_set() || !g_carriers_done || !g_bc_done) return;
    g_others_over = false;
    const std::set<int> played = std::move(g_others_played);
    g_others_played.clear();
    if (g_online_cos != carrier::kRandom || played.empty()) return;
    for (int fid : played) {
        if (!g_f.count(fid)) continue;
        const std::string was = carrier_name(fid);
        g_f[fid].draw_again = true;
        set_carrier(fid);
        logf("[F%d] Outfit Others See, Random: %s after this set, %s in the next one", fid, was.c_str(), carrier_name(fid).c_str());
    }
    safety_net();
}

// Asks the game for a profile when the save holds something the server does not have. Game thread, never in Battle Settings (the
// menu sends its own), never while a set runs.
void resend_tick(uint32_t ev) {
    if (g_rs_mode == resend::Mode::Off) return;
    const uint64_t now = GetTickCount64();
    {
        std::lock_guard lk(g_alias_mx);
        if (ev & EV_SET_OVER) logf("profile: the online match's flow ended: the set is over");
        if (ev & EV_TITLE_END) g_rs.title_left(now);
        if (g_rs.too_long(now))
            logf("profile: asked for again, and none was sent in %llu s%s", resend::Asker::kAnswer / 1000, g_rs.stopped() ? ": not asked again in this session" : "");
        if (g_rs_off && g_rs.idle()) {
            g_rs_off = false;
            g_rs_mode = resend::Mode::Off;
            logf("profile: asked for again between sets: off");
            return;
        }
        if (!g_boot_done || !g_rs.moment(now, g_menu_open)) return;
    }
    // Never before the game has the account's settings from the server: an upload then would replace them with whatever is there
    auto* data = api().get_managed_singleton(kRsManager);
    bool k1 = false, k2 = false;
    const bool have = alive(data) && call_bool(data, "get_IsDownload", {}, &k1), coming = alive(data) && call_bool(data, "get_IsDownloading", {}, &k2);
    const int queue = !k1 || !k2 ? -1 : have && !coming ? 1 : 0;
    {
        std::lock_guard lk(g_alias_mx);
        safety_net();                                            // the save as the profile's own hook makes it: Random's next draw, a Random colour's
        const resend::Save save = save_sends();
        const std::vector<int> due = g_rs_book.due(save);
        const bool usable = g_rs_mode == resend::Mode::On && g_rs_upload && resend_callbacks();
        const char* why = g_rs.why();
        const auto what = g_rs.decide(now, !due.empty(), queue, usable);
        if (what == resend::Asker::Do::Later || due.empty()) return;
        if (what == resend::Asker::Do::Nothing) {
            static int told = 0;
            if (told++ < 20)
                logf("profile: %s and the server does not have %s: not asked for (%s): the opponent sees the last one sent until Battle Settings is "
                     "opened and closed", why, resend_text(due, save).c_str(),
                     g_rs_mode == resend::Mode::Log ? "log only" : queue < 0 ? "whether the game has the account's settings is not known" : !g_rs_upload ? "the method is not the one known"
                     : !usable ? "no empty callback could be made" : "the game's settings stayed on their way");
            return;
        }
        logf("profile: %s: asked for again: %s", why, resend_text(due, save).c_str());
    }
    bool threw = true;                                           // (not under g_alias_mx: the hooks of the call take it)
    const int depth = tl_profile_depth;                          // (a method that throws runs no post hook)
    try { threw = call(g_rs_upload, data, { g_rs_none[0], g_rs_none[1], g_rs_none[2], g_rs_none[3] }).exception_thrown; } catch (...) {}
    if (threw) { tl_profile_depth = depth; logf("profile: UploadData threw"); }
}
void post_profile(void**, REFrameworkTypeDefinitionHandle, unsigned long long) {
    if (tl_profile_depth > 0 && --tl_profile_depth > 0) return;
    if (!g_swapped_n.load(std::memory_order_relaxed)) return;     // nothing swapped (menu closed): no lock
    try { std::lock_guard lk(g_alias_mx); if (!g_swapped.empty()) put_back_swapped(); } catch (...) {}
}

// ---- hook: an outfit's visual manifest created (the game mounted its folder) ----
// May run on a loading thread: it only records the event (runtime costume options follow it, rto.cpp).
int pre_holder_ctor(int, void**, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    if (g_closing.load(std::memory_order_relaxed)) return REFRAMEWORK_HOOK_CALL_ORIGINAL;
    int64_t pt = perf::begin(); post(EV_HOLDER); perf::end(perf::HkCosHolderCtor, pt);
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}

// ---- hook: the game's list of a fighter's outfits (CostumeInventory.GetCostumeNoList(chara)) ----
// While NSFW outfits are hidden, the fighter's NSFW outfits are taken out of the list it returns (a new list, the
// caller's only: the Color Mod adds to ColorInventory.GetColorList's the same way), and so are, always, the outfits
// costume_slots.ini hides. Nothing else is read or written.
thread_local int tl_list_fighter = -1;
std::mutex g_list_mx;                                   // the list type's methods, resolved once
TD* g_list_td = nullptr;
Method *g_list_count = nullptr, *g_list_item = nullptr, *g_list_remove = nullptr;

int pre_costume_list(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    tl_list_fighter = (argc >= 3 && !g_closing.load(std::memory_order_relaxed) && (g_hidden_slots || g_hide_nsfw.load(std::memory_order_relaxed)))
                          ? static_cast<int32_t>(reinterpret_cast<uintptr_t>(argv[2])) : -1;
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
void drop_nsfw_from_list(Obj* list, const std::vector<uint32_t>& nos) {
    std::lock_guard lk(g_list_mx);
    TD* td = list->get_type_definition();
    if (td != g_list_td) {
        g_list_td = td;
        g_list_count = method_of(td, "get_Count", 0);
        g_list_item = method_of(td, "get_Item", 1);
        g_list_remove = method_of(td, "RemoveAt", 1);
    }
    if (!g_list_count || !g_list_item || !g_list_remove) return;
    auto rc = call(g_list_count, list);
    if (rc.exception_thrown) return;
    std::vector<uint32_t> listed;
    for (int i = 0, n = static_cast<int>(rc.dword); i < n; ++i) {
        auto r = call(g_list_item, list, { arg_i32(i) });
        if (r.exception_thrown) return;
        listed.push_back(r.dword);
    }
    for (int i : ownership::nsfw_drops(listed, nos))
        if (!call(g_list_remove, list, { arg_i32(i) }).exception_thrown) g_list_drops.fetch_add(1, std::memory_order_relaxed);
}
void post_costume_list(void** ret_val, REFrameworkTypeDefinitionHandle, unsigned long long) {
    const int fid = tl_list_fighter;
    tl_list_fighter = -1;
    if (fid < 0 || !ret_val || !*ret_val) return;
    auto it = g_hide_nsfw.load(std::memory_order_relaxed) ? g_nsfw_nos.find(fid) : g_nsfw_nos.end();
    auto hd = g_hidden_nos.find(fid);
    if (it == g_nsfw_nos.end() && hd == g_hidden_nos.end()) return;
    std::vector<uint32_t> both;   // (the NSFW ones alone, or the hidden ones alone: no copy)
    if (it != g_nsfw_nos.end() && hd != g_hidden_nos.end()) {
        both = it->second;
        both.insert(both.end(), hd->second.begin(), hd->second.end());
    }
    const std::vector<uint32_t>& nos = !both.empty() ? both : it != g_nsfw_nos.end() ? it->second : hd->second;
    try { drop_nsfw_from_list(reinterpret_cast<Obj*>(*ret_val), nos); } catch (...) {}
}

// ---- hook: a Random outfit's Color row (ColorInventory.GetColorList(chara, costume)) ----
// Its one colour (insert_colors) is named Random, the game's own word in its language (words.hpp, G::Random): that entry of the
// list the game asked for, written through the core (as the Color Mod names its own entries in this list, which it hooks too:
// REFramework calls both; it adds nothing to a Random outfit's list). Hooked once the code check passed (R18).
thread_local bool tl_rand_colours = false;
std::mutex g_cl_mx;                                     // the list type's methods, resolved once
TD* g_cl_td = nullptr;
Method *g_cl_count = nullptr, *g_cl_item = nullptr;
codecheck::Batch g_cl_check;
bool g_cl_check_started = false, g_cl_hooked = false, g_rs_hooked = false;

thread_local int tl_cl_fid = -1, tl_cl_cos = -1;      // a game outfit's Color row asked for (rand_seen_row)
std::map<std::pair<int, int>, int> g_row_len;           // under g_cl_mx: each row's length when its colours were read

int pre_color_list(int argc, void** argv, REFrameworkTypeDefinitionHandle*, unsigned long long) {
    const bool on = argc >= 4 && !g_closing.load(std::memory_order_relaxed);
    const int fid = on ? arg_int(argv[2]) : -1, cos = on ? arg_int(argv[3]) : -1;
    tl_rand_colours = on && is_random(fid, cos);
    const bool game = on && fid > 0 && cos >= 0 && !is_slot(fid, cos);
    tl_cl_fid = game ? fid : -1;
    tl_cl_cos = game ? cos : -1;
    return REFRAMEWORK_HOOK_CALL_ORIGINAL;
}
// A game outfit's colours as its Color row lists them (each number once: the Color Mod's entries and Random value ride on 1),
// for the draws of that outfit (rand_colours_of). Read again when the row's length changed: the Edit Character screen asks
// for it every frame. The numbers are taken under g_cl_mx, kept under g_alias_mx (never both).
void rand_seen_row(Obj* list, int fid, int cos) {
    std::vector<int> nos;
    {
        std::lock_guard lk(g_cl_mx);
        TD* td = list->get_type_definition();
        if (td != g_cl_td) {
            g_cl_td = td;
            g_cl_count = method_of(td, "get_Count", 0);
            g_cl_item = method_of(td, "get_Item", 1);
        }
        if (!g_cl_count || !g_cl_item) return;
        auto rc = call(g_cl_count, list);
        if (rc.exception_thrown) return;
        const int n = static_cast<int>(rc.dword);
        int& len = g_row_len[{ fid, cos }];
        if (n <= 0 || n == len) return;
        for (int i = 0; i < n && i < 64; ++i) {
            Obj* ci = call_obj(g_cl_item, list, { arg_i32(i) });
            int32_t no = -1;
            if (ci && get_i32(ci, "<No>k__BackingField", no) && no >= 0 && no < rnd::kEntryMin && std::find(nos.begin(), nos.end(), no) == nos.end())
                nos.push_back(no);
        }
        len = n;
    }
    if (nos.empty()) return;
    std::lock_guard lk(g_alias_mx);
    std::vector<int>& was = g_row_colours[{ fid, cos }];
    if (was == nos) return;
    was = nos;
    logf("[F%d] Random: %s's Color row lists %zu colours", fid, ownership::outfit_label(cos).c_str(), nos.size());
}
void name_random_colours(Obj* list) {
    const SF6CoreAPI* core = ui::core();
    if (!core || !SF6CORE_HAS(core, obj_set_string)) return;
    std::lock_guard lk(g_cl_mx);
    TD* td = list->get_type_definition();
    if (td != g_cl_td) {
        g_cl_td = td;
        g_cl_count = method_of(td, "get_Count", 0);
        g_cl_item = method_of(td, "get_Item", 1);
    }
    if (!g_cl_count || !g_cl_item) return;
    auto rc = call(g_cl_count, list);
    if (rc.exception_thrown) return;
    const std::string word = words::game(words::G::Random);
    for (int i = 0, n = static_cast<int>(rc.dword); i < n && i < 16; ++i) {
        Obj* ci = call_obj(g_cl_item, list, { arg_i32(i) });
        int32_t no = -1;
        if (!ci || !get_i32(ci, "<No>k__BackingField", no) || no != 0) continue;   // (the Color Mod's entries ride on colour 1)
        if (str(get_obj(ci, "<Name>k__BackingField")) == word) continue;
        core->obj_set_string(ui::client(), ci, "<Name>k__BackingField", word.c_str());
    }
}
void post_color_list(void** ret_val, REFrameworkTypeDefinitionHandle, unsigned long long) {
    const bool rnd_row = tl_rand_colours;
    const int fid = tl_cl_fid, cos = tl_cl_cos;
    tl_rand_colours = false;
    tl_cl_fid = tl_cl_cos = -1;
    if ((!rnd_row && fid < 0) || !ret_val || !*ret_val || g_closing.load(std::memory_order_relaxed)) return;
    try {
        if (rnd_row) name_random_colours(reinterpret_cast<Obj*>(*ret_val));
        else rand_seen_row(reinterpret_cast<Obj*>(*ret_val), fid, cos);
    } catch (...) {}
}

// ---- hooks: screens ----
template <perf::Id ID> int pre_menu_open(int, void**, REFrameworkTypeDefinitionHandle*, unsigned long long)  { if (g_closing.load(std::memory_order_relaxed)) return REFRAMEWORK_HOOK_CALL_ORIGINAL; int64_t pt = perf::begin(); post(EV_MENU_OPEN); perf::end(ID, pt); return REFRAMEWORK_HOOK_CALL_ORIGINAL; }
template <perf::Id ID> int pre_menu_close(int, void**, REFrameworkTypeDefinitionHandle*, unsigned long long) { if (g_closing.load(std::memory_order_relaxed)) return REFRAMEWORK_HOOK_CALL_ORIGINAL; int64_t pt = perf::begin(); post(EV_MENU_CLOSE); perf::end(ID, pt); return REFRAMEWORK_HOOK_CALL_ORIGINAL; }
// (a new select screen's Random draws start here, in the hook: rand_select_start)
template <perf::Id ID> int pre_select_start(int, void**, REFrameworkTypeDefinitionHandle*, unsigned long long) { if (g_closing.load(std::memory_order_relaxed)) return REFRAMEWORK_HOOK_CALL_ORIGINAL; int64_t pt = perf::begin(); try { rand_select_start(); } catch (...) {} post(EV_SELECT_START); perf::end(ID, pt); return REFRAMEWORK_HOOK_CALL_ORIGINAL; }
template <perf::Id ID> int pre_select_end(int, void**, REFrameworkTypeDefinitionHandle*, unsigned long long)   { if (g_closing.load(std::memory_order_relaxed)) return REFRAMEWORK_HOOK_CALL_ORIGINAL; int64_t pt = perf::begin(); post(EV_SELECT_END); perf::end(ID, pt); return REFRAMEWORK_HOOK_CALL_ORIGINAL; }
int pre_title_end(int, void**, REFrameworkTypeDefinitionHandle*, unsigned long long)    { if (g_closing.load(std::memory_order_relaxed)) return REFRAMEWORK_HOOK_CALL_ORIGINAL; int64_t pt = perf::begin(); post(EV_TITLE_END); perf::end(perf::HkCosTitleOnDestroy, pt); return REFRAMEWORK_HOOK_CALL_ORIGINAL; }

// What the account really owns, read again (true_owner.hpp, game thread; Wael 24/11/2026): when an answer may have changed (the
// tables read at last, a purchase, Steam), the carriers are decided again if the ownership of the one asked for changed, and the saves get
// the decision again (safety_net, at the tick's end)
void own_refresh(const char* why) {
    if (!trueown::refresh(why)) return;
    g_save_check = true;
    const int want = g_online_cos;
    for (int fid : g_fighters)   // (the setting on Outfit 1: no carrier to change; a change of the setting decides them again)
        if (auto it = g_f.find(fid); want != carrier::kOutfit1 && it != g_f.end()
            && (want == carrier::kRandom ? others_cards(fid) != it->second.deck.made_of : trueown::outfit(fid, want) != it->second.want_own)) {
            g_carrier_apply = true;
            break;
        }
}

} // namespace

bool display_nsfw() { return g_show_nsfw; }
int random_outfit(int fighter) { auto r = g_random_no.find(fighter); return r == g_random_no.end() ? -1 : r->second; }
bool registry_slot(int fighter, int costume) { return is_slot(fighter, costume); }
bool slot_hidden(int fighter, int costume) {
    auto f = g_slot_of.find(fighter);
    if (f == g_slot_of.end()) return false;
    auto c = f->second.find(costume);
    return c != f->second.end() && g_slots[c->second].hidden;
}

// The in-game row "Display NSFW Outfits" (nsfw_option.cpp) exists: settings.json is followed (read now) even when
// no NSFW outfit or option is installed, so the row shows the file.
void nsfw_row_present(bool on) {
    g_nsfw_row = on;
    if (on) read_nsfw_setting("row");
}

// The row was changed in the game (core callback, game thread): written to settings.json and applied at once
// (ownership and the Outfit 1 fallback run on the next tick, outside Battle Settings).
void set_display_nsfw(bool on) {
    CreateDirectoryA("reframework/data/SF6_CostumeSlots_data", nullptr);
    const bool ok = write_file(kSettings, settings_with_nsfw(on));
    if (ok) g_settings_stamp = settings_stamp();
    logf("costumes: Display NSFW Outfits %s (option row)%s", on ? "on" : "off", ok ? "" : ": settings.json NOT written");
    if (on == g_show_nsfw) return;
    set_show_nsfw(on);
    g_nsfw_apply = true;
}

int online_outfit() { return g_online_cos; }
namespace {
// "title_pack" and "skip_intro" (the title-screen packs, read by the loader at the next launch): read from settings.json
// when its stamp changes, kept apart from the NSFW reading above because nothing here applies to the running game.
std::string g_title_pack;         // "" = the game's own, a pack key, or "random"
bool g_skip_intro = false;
bool g_online_damage = false;     // "online_damage": Options' Character Damage Online (replay_damage.cpp)
int g_throw_kd = 0;               // "throw_kd": Options' Throw Knockdown, frames taken off (throw_kd.cpp): 0 (Off) .. 30
int g_throw_kd_online = throwkd::kOnlineDefault;   // "throw_kd_online": Options' Throw Knockdown Online, 0 (Off) .. 30, missing: 10
int g_throw_prot = 0, g_throw_prot_online = 0;     // "throw_prot" / "throw_prot_online": Options' Throw Protection (Online), 0 Game .. 15
int g_throw_dist = 0, g_throw_dist_online = 0;     // "throw_dist" / "throw_dist_online": Options' Throw Distance (Online), cm, 0 Game .. 100
int g_raw_dr = 0, g_raw_dr_online = 0;   // "raw_dr" / "raw_dr_online": Options' Parry Drive Rush Specials (Online) (raw_dr.cpp): 0 Game, 1 Blocked
bool g_two_pc_diag = false;       // "two_pc_diag": the 2-PC Test Room match's sync log and probe (two_pc.cpp), off when missing
bool g_two_pc_vanilla = false;    // "two_pc_vanilla": the 2-PC test's player without the mod (handshake.cpp), off when missing
bool g_hs_offline_test = false;   // "hs_offline_test": the handshake run in an offline Versus, told, never applied (handshake.cpp)
resend::Mode g_resend_profile = resend::Mode::Off;   // "resend_profile": the fighter profile asked for again between sets, off when missing (profile_resend_logic.hpp)
int g_test_room_slots = 0;        // "test_room_slots": the Custom Room slots last saved as a Test Room (throw_kd.cpp), 4 bits
uint64_t g_title_stamp = 0;
void read_title_settings() {
    const uint64_t st = settings_stamp();
    if (st == g_title_stamp) return;
    g_title_stamp = st;
    g_title_pack.clear();
    g_skip_intro = false;
    g_online_damage = false;
    g_throw_kd = 0;
    g_throw_kd_online = throwkd::kOnlineDefault;
    g_throw_prot = g_throw_prot_online = 0;
    g_throw_dist = g_throw_dist_online = 0;
    g_raw_dr = g_raw_dr_online = 0;
    g_two_pc_diag = g_two_pc_vanilla = g_hs_offline_test = false;
    g_test_room_slots = 0;
    g_resend_profile = resend::Mode::Off;
    if (!st) return;
    std::string text = read_file(kSettings);
    if (text.compare(0, 3, "ï»¿") == 0) text.erase(0, 3);
    Json j;
    if (!json_parse(text, j)) return;
    if (const Json* t = j.get("title_pack"); t && t->kind == Json::String) g_title_pack = t->s;
    if (const Json* k = j.get("skip_intro"); k && k->kind == Json::Bool) g_skip_intro = k->b;
    if (const Json* k = j.get("online_damage"); k && k->kind == Json::Bool) g_online_damage = k->b;
    if (const Json* k = j.get("throw_kd"); k && k->kind == Json::Number) g_throw_kd = throwkd::sanitize(k->as_int());
    if (const Json* k = j.get("throw_kd_online"); k && k->kind == Json::Number) g_throw_kd_online = throwkd::sanitize(k->as_int());
    if (const Json* k = j.get("throw_prot"); k && k->kind == Json::Number) g_throw_prot = throwkd::sanitize_prot(k->as_int());
    if (const Json* k = j.get("throw_prot_online"); k && k->kind == Json::Number) g_throw_prot_online = throwkd::sanitize_prot(k->as_int());
    if (const Json* k = j.get("throw_dist"); k && k->kind == Json::Number) g_throw_dist = throwkd::sanitize_dist(k->as_int());
    if (const Json* k = j.get("throw_dist_online"); k && k->kind == Json::Number) g_throw_dist_online = throwkd::sanitize_dist(k->as_int());
    if (const Json* k = j.get("raw_dr"); k && k->kind == Json::Number) g_raw_dr = rawdr::sanitize(k->as_int());
    if (const Json* k = j.get("raw_dr_online"); k && k->kind == Json::Number) g_raw_dr_online = rawdr::sanitize(k->as_int());
    if (const Json* k = j.get("two_pc_diag"); k) g_two_pc_diag = (k->kind == Json::Bool && k->b) || (k->kind == Json::Number && k->as_int() == 1);
    if (const Json* k = j.get("two_pc_vanilla"); k) g_two_pc_vanilla = (k->kind == Json::Bool && k->b) || (k->kind == Json::Number && k->as_int() == 1);
    if (const Json* k = j.get("hs_offline_test"); k) g_hs_offline_test = (k->kind == Json::Bool && k->b) || (k->kind == Json::Number && k->as_int() == 1);
    if (const Json* k = j.get("resend_profile"); k) g_resend_profile = resend::mode_of(k->kind == Json::Bool, k->b, k->s);
    else if (const Json* o = j.get("online_outfit"); o && o->kind == Json::String && carrier::wanted_of(o->s) == carrier::kRandom)
        g_resend_profile = resend::Mode::On;   // (Random is another outfit after each set: only a profile sent then shows it)
    if (const Json* k = j.get("test_room_slots"); k && k->kind == Json::Number) g_test_room_slots = static_cast<int>(throwkd::sanitize_slots(k->as_int()));
}
void write_title_setting(const char* key, const Json& v) {
    CreateDirectoryA("reframework/data/SF6_CostumeSlots_data", nullptr);
    const bool ok = write_file(kSettings, settings_with(key, v));
    if (ok) g_settings_stamp = settings_stamp();
    g_title_stamp = 0;            // read again on the next call
    logf("costumes: %s changed (option row)%s", key, ok ? "" : ": settings.json NOT written");
}
} // namespace

// The row "Outfit Others See" was changed in the game (core callback, game thread): written to settings.json, applied on
// the next tick outside Battle Settings (carriers decided again, the saves that hold a slot's carrier moved)
void set_online_outfit(int costume) {
    CreateDirectoryA("reframework/data/SF6_CostumeSlots_data", nullptr);
    Json v;
    v.kind = Json::String;
    v.s = carrier::wanted_text(costume);
    const bool ok = write_file(kSettings, settings_with("online_outfit", v));
    if (ok) g_settings_stamp = settings_stamp();
    logf("costumes: Outfit Others See: %s (option row)%s", v.s.c_str(), ok ? "" : ": settings.json NOT written");
    if (costume == g_online_cos) return;
    forget_trouble();
    g_online_cos = costume;
    g_carrier_apply = true;
}

bool random_pool(std::vector<std::string>& keys) {
    keys.clear();
    std::string text = read_file(kSettings);
    if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) text.erase(0, 3);
    Json j;
    if (text.empty() || !json_parse(text, j)) return false;
    const Json* a = j.get("title_random_pool");
    if (!a || a->kind != Json::Array) return false;
    for (const Json& k : a->arr) if (k.kind == Json::String && !k.s.empty()) keys.push_back(k.s);
    return true;
}
void set_random_pool(const std::vector<std::string>& keys) {
    Json v;
    v.kind = Json::Array;
    for (const std::string& k : keys) {
        Json e;
        e.kind = Json::String;
        e.s = k;
        v.arr.push_back(e);
    }
    write_title_setting("title_random_pool", v);
}
std::string title_pack() { read_title_settings(); return g_title_pack; }
bool skip_intro() { read_title_settings(); return g_skip_intro; }
bool online_damage() { read_title_settings(); return g_online_damage; }
void set_online_damage(bool on) {
    Json v;
    v.kind = Json::Bool;
    v.b = on;
    write_title_setting("online_damage", v);
}
int throw_kd() { read_title_settings(); return g_throw_kd; }
void set_throw_kd(int frames) {
    Json v;
    v.kind = Json::Number;
    v.num = throwkd::sanitize(frames);
    write_title_setting("throw_kd", v);
}
int throw_kd_online() { read_title_settings(); return g_throw_kd_online; }
void set_throw_kd_online(int frames) {
    Json v;
    v.kind = Json::Number;
    v.num = throwkd::sanitize(frames);
    write_title_setting("throw_kd_online", v);
}
int throw_prot() { read_title_settings(); return g_throw_prot; }
void set_throw_prot(int frames) {
    Json v;
    v.kind = Json::Number;
    v.num = throwkd::sanitize_prot(frames);
    write_title_setting("throw_prot", v);
}
int throw_prot_online() { read_title_settings(); return g_throw_prot_online; }
void set_throw_prot_online(int frames) {
    Json v;
    v.kind = Json::Number;
    v.num = throwkd::sanitize_prot(frames);
    write_title_setting("throw_prot_online", v);
}
int throw_dist() { read_title_settings(); return g_throw_dist; }
void set_throw_dist(int cm) {
    Json v;
    v.kind = Json::Number;
    v.num = throwkd::sanitize_dist(cm);
    write_title_setting("throw_dist", v);
}
int throw_dist_online() { read_title_settings(); return g_throw_dist_online; }
void set_throw_dist_online(int cm) {
    Json v;
    v.kind = Json::Number;
    v.num = throwkd::sanitize_dist(cm);
    write_title_setting("throw_dist_online", v);
}
int raw_dr() { read_title_settings(); return g_raw_dr; }
void set_raw_dr(int v) {
    Json j;
    j.kind = Json::Number;
    j.num = rawdr::sanitize(v);
    write_title_setting("raw_dr", j);
}
int raw_dr_online() { read_title_settings(); return g_raw_dr_online; }
void set_raw_dr_online(int v) {
    Json j;
    j.kind = Json::Number;
    j.num = rawdr::sanitize(v);
    write_title_setting("raw_dr_online", j);
}
int test_room_slots() { read_title_settings(); return g_test_room_slots; }
bool two_pc_diag() { read_title_settings(); return g_two_pc_diag; }
bool two_pc_vanilla() { read_title_settings(); return g_two_pc_vanilla; }
bool hs_offline_test() { read_title_settings(); return g_hs_offline_test; }
void set_test_room_slots(int slots) {
    Json v;
    v.kind = Json::Number;
    v.num = throwkd::sanitize_slots(slots);
    write_title_setting("test_room_slots", v);
}
void set_title_pack(const std::string& key) {
    Json v;
    v.kind = Json::String;
    v.s = key;
    write_title_setting("title_pack", v);
}
void set_skip_intro(bool on) {
    Json v;
    v.kind = Json::Bool;
    v.b = on;
    write_title_setting("skip_intro", v);
}
// "ui_choices" (the interface packs' ticks, ui_packs.cpp): read whenever asked (the editor opens, a tick changes), written whole
Json ui_choices() {
    std::string text = read_file(kSettings);
    if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) text.erase(0, 3);
    Json j, out;
    out.kind = Json::Object;
    if (json_parse(text, j) && j.kind == Json::Object)
        if (const Json* c = j.get("ui_choices"); c && c->kind == Json::Object) out = *c;
    return out;
}
bool set_ui_choices(const Json& v) {
    CreateDirectoryA("reframework/data/SF6_CostumeSlots_data", nullptr);
    const bool ok = write_file(kSettings, settings_with("ui_choices", v));
    if (ok) g_settings_stamp = settings_stamp();
    g_title_stamp = 0;
    logf("costumes: ui_choices changed (%zu pack(s) with a choice)%s", v.obj.size(), ok ? "" : ": settings.json NOT written");
    return ok;
}
// "voice_choices" (voice_choice.cpp: a fighter's voice mod chosen in the game's Character-Specific Settings): as ui_choices
Json voice_choices() {
    std::string text = read_file(kSettings);
    if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) text.erase(0, 3);
    Json j, out;
    out.kind = Json::Object;
    if (json_parse(text, j) && j.kind == Json::Object)
        if (const Json* c = j.get("voice_choices"); c && c->kind == Json::Object) out = *c;
    return out;
}
bool set_voice_choices(const Json& v) {
    CreateDirectoryA("reframework/data/SF6_CostumeSlots_data", nullptr);
    const bool ok = write_file(kSettings, settings_with("voice_choices", v));
    if (ok) g_settings_stamp = settings_stamp();
    g_title_stamp = 0;
    logf("costumes: voice_choices changed (%zu fighter(s) with a voice mod)%s", v.obj.size(), ok ? "" : ": settings.json NOT written");
    return ok;
}

// ---------------------------------------------------------------------------------------------
// Module entry points
// ---------------------------------------------------------------------------------------------

void init() {
    load_registry();
    read_nsfw_setting("start");
    load_state();
    for (int fid : g_fighters) g_f[fid];
    // Manager mode: the ownership rules of the Manager's Slotsloader, read once (they stay until the game is closed)
    std::string why;
    g_managed = installed_by_manager(why);
    if (g_managed) {
        const bool check = !marker::opt_out_present(L"reframework\\data\\SF6_CostumeSlots_data");
        g_book.set_manager_rules(check);
        logf("costumes: Manager mode (installed by the Slotsloader Manager; manager_installs.json: %s): Outfit 1 and DriveTech "
             "slots always shown%s", why.c_str(), check ? "" : ", ownership filter inactive");
    } else if (!why.empty()) {
        logf("costumes: manager_installs.json: %s: normal mode (not the Slotsloader Manager's install)", why.c_str());
    }
}

bool manager_mode() { return g_managed; }

void install_hooks() {
    if (g_slots.empty()) { logf("costumes: no slot, no hook"); return; }
    auto* tdb = api().tdb();
    hook_all(tdb->find_type("app.battle.assets.FighterVisualHolder"), ".ctor", pre_holder_ctor, nullptr);
    // online alias (see "Online alias")
    auto* bfm = tdb->find_type("app.battle.BattleFlowMap");
    m_fd_set_ow = method_of(tdb->find_type("app.battle.FighterDesc"), "SetOverwriteDesc", 2);
    m_fd_reset_ow = method_of(tdb->find_type("app.battle.FighterDesc"), "ResetOverwriteDesc", 0);
    m_fd_get_cos = method_of(tdb->find_type("app.battle.FighterDesc"), "GetCostume", 0);
    m_req_load = method_of(bfm, "requestNotManagedFighterAssetLoad", 4);
    m_req_unload = method_of(bfm, "requestNotManagedFighterAssetUnload", 4);
    m_req_managed = method_of(bfm, "requestManagedFighterAssetLoad", 4);
    if (m_fd_set_ow && m_fd_reset_ow && m_fd_get_cos && m_req_load && m_req_unload && m_req_managed) {
        hook_all(bfm, "requestNotManagedFighterAssetLoad", pre_asset_load, nullptr);
        hook_all(bfm, "requestNotManagedFighterAssetUnload", pre_asset_unload, nullptr);
        hook_all(bfm, "requestManagedFighterAssetLoad", pre_managed_load, nullptr);
        hook_all(bfm, "setupFighterAsset", pre_setup_fighters, nullptr);
        hook_all(bfm, "SetupReloadBattleAsset", pre_reload_setup, nullptr);
        g_draw_hooks = true;
        // the CPU battles of the Battle Hub load their fighters themselves (Learning AI / V-Rival, exam, cabinet CPU)
        auto first_param = [](Method* m) {
            auto ps = m->get_params();
            auto* pt = ps.empty() ? nullptr : reinterpret_cast<TD*>(ps[0].t);
            return pt ? pt->get_full_name() : std::string();
        };
        auto by_param = [&](TD* td, const char* name, uint32_t n, const char* param0) -> Method* {
            for (auto* ty = td; ty; ty = ty->get_parent_type())
                for (auto* m : ty->get_methods())
                    if (m && m->get_name() && !strcmp(m->get_name(), name) && m->get_num_params() == n
                        && first_param(m).find(param0) != std::string::npos) return m;
            return nullptr;
        };
        auto* cpu = tdb->find_type("app.battle.CpuBattleFlowMapBase");
        m_scn_path_fd = by_param(tdb->find_type("app.constant.scn"), "getFighterPath", 2, "FighterDesc");
        m_req_assets = by_param(tdb->find_type("app.FlowMapBase"), "requestLoadAssets", 6, "IEnumerable");
        if (cpu && m_scn_path_fd && m_req_assets && m_scn_path_fd->is_static())
            hook_all(cpu, "LoadBattleAsset", pre_cpu_load, nullptr);
        else
            logf("costumes: the CPU battles' fighter load is not as known (flow map %d, getFighterPath(FighterDesc) %d, requestLoadAssets(paths) %d): "
                 "no slot in a Learning AI match", cpu ? 1 : 0, m_scn_path_fd ? 1 : 0, m_req_assets ? 1 : 0);
        // V-Rival's own outfit popup, and the request that tells the server its match starts (see "V-Rival")
        hook_all(tdb->find_type("app.battle.bBattleFlow"), "startSendRivalAiFightStart", pre_rival_start, nullptr);
        hook_all(tdb->find_type("app.UIFlowRivalAiServerMenuTop.PlayerCharacterSelectBase"), "OnEnter", pre_vr_player, nullptr);
        hook_all(tdb->find_type("app.UIFlowRivalAiServerMenuTop.GuestEventPlayerCharacterSelect"), "OnEnter", pre_vr_player, nullptr);
        hook_all(tdb->find_type("app.UIFlowRivalAiServerMenuTop.AiCharacterSelectBase"), "OnEnter", pre_vr_opponent, nullptr);
        hook_all(tdb->find_type("app.UIFlowRivalAiServerMenuTop.WaitStampChallengeTransitionAiBattle"), "OnEnter", pre_vr_from_save, nullptr);
        if (auto* vp = tdb->find_type("app.UIFlowRivalAiServerMenuTop.Param"))
            for (const char* m : { "SetupRivalAiBattleParam", "SetupGuestEventBattleParam" }) hook_all(vp, m, pre_vr_from_save, nullptr);
        hook_all(tdb->find_type("app.UIFlowRivalAiServerMenuTop"), "Start", pre_vr_open, nullptr);
        hook_all(tdb->find_type("app.UIPartsMatchingFighterSetting"), "GetInitCursorData_Default", pre_init_cursor, post_init_cursor);
        hook_all(tdb->find_type("app.UIFlowGenericCharacterSetting.Param"), "WaitFlowOnEnd", pre_vr_popup_end, nullptr);
    } else logf("costumes: the battle description's costume override is missing (game update?): no alias");
    // the fighter profile sent to the server: built, sent, checked (see "the fighter profile")
    read_title_settings();
    g_rs_mode = g_resend_profile;
    if (auto* tdm = tdb->find_type("app.TemporarilyDataManager"))
    {
        if (g_rs_mode != resend::Mode::Off) resend_find();
        hook_all(tdm, "CreatePostFighterProfileBody", pre_profile_build, post_profile);   // (pre_profile and, while it is on, the book)
        hook_all(tdm, "UploadData", pre_profile_upload, post_profile);
        hook_all(tdm, "InvalidCheck", pre_profile, post_profile);
    }
    auto* ms = tdb->find_type("app.UIFlowMatchingSetting.Param");
    hook_all(ms, "CreatedObject", pre_menu_open<perf::HkCosMenuCreatedObject>, nullptr);
    hook_all(ms, "ShowedObject", pre_menu_open<perf::HkCosMenuShowedObject>, nullptr);
    // closing: OnEnd is not called when the menu is left with Esc (30/09). HidObject is; a sub-menu
    // may hide it too, which the handlers tolerate (ShowedObject puts the slot back)
    hook_all(ms, "HidObject", pre_menu_close<perf::HkCosMenuHidObject>, nullptr);
    hook_all(ms, "OnEnd", pre_menu_close<perf::HkCosMenuOnEnd>, nullptr);
    auto* fs = tdb->find_type("app.battle.bBattleFighterSelectFlow");
    hook_all(fs, "start", pre_select_start<perf::HkCosFlowStart>, nullptr);
    hook_all(fs, "onDestroy", pre_select_end<perf::HkCosFlowOnDestroy>, nullptr);
    hook_all(fs, "setupFighterDesc", nullptr, post_select_desc);           // Random: the select's draw in the description
    // Arcade's select is its own flow (bBattleArcadeFighterSelectFlow.setupBattleDesc writes the description; seen 17/11:
    // without it the description kept the Random outfit while the select had loaded the draw: a black screen for ever)
    if (auto* afs = tdb->find_type("app.battle.bBattleArcadeFighterSelectFlow")) hook_all(afs, "setupBattleDesc", nullptr, post_select_desc);
    if (auto* sfc = tdb->find_type("app.menu.SelectedFighterCtrl")) {       // Random: the draw where the select loads it
        hook_all(sfc, "SetFighterSetting", pre_sel_setting, nullptr);
        hook_all(sfc, "SetFighterSetting_Color", pre_sel_colour, nullptr);
        hook_all(sfc, "GetColorIndex", pre_sel_colour_index, post_sel_colour_index);
    }
    auto* ui = tdb->find_type("app.UIFlowUI10501");
    hook_all(ui, "Start", pre_select_start<perf::HkCosUI10501Start>, nullptr);
    hook_all(ui, "End", pre_select_end<perf::HkCosUI10501End>, nullptr);
    hook_all(tdb->find_type("app.menu.UIFlowTitle"), "onDestroy", pre_title_end, nullptr);
    // Only with NSFW outfits installed or outfits costume_slots.ini hides: a fighter's outfit list, without them while they are hidden
    if (g_nsfw_slots || g_hidden_slots) hook_all(tdb->find_type("app.InventoryManager.CostumeInventory"), "GetCostumeNoList", pre_costume_list, post_costume_list);
    // The Color rows, once the code check (R18) passed (tick): the Random outfits' one value named Random, and the colours a
    // game outfit's row lists (a Random colour's draws, any character)
    {
        TD* ci = tdb->find_type("app.InventoryManager.ColorInventory");
        g_cl_check.add(ci ? method_of(ci, "GetColorList", 2) : nullptr, "app.InventoryManager.ColorInventory.GetColorList(Int32, Int32)");
        // (the profile asked for again: the same check for the methods it follows, a set's begin and end are followed while it is off too)
        for (auto& e : g_rs_ends) {
            e.td = tdb->find_type(e.type);
            e.end = e.td ? method_of(e.td, "onEnd", 3) : nullptr;
            g_cl_check.add(e.end, std::string(e.type) + ".onEnd(Index, Index, FlowMap.eID)");
        }
        g_cl_check.start("reframework/data/SF6_CostumeSlots_data/codecheck_random.txt", "costumes: Random's Color row");
        g_cl_check_started = true;
    }
    // Opponent Outfit Settings: the summary of a fighter with more outfits than its labels (opp_summary.cpp)
    oppsum::install_hooks();
}

bool busy() {
    if (g_slots.empty()) return false;
    if (!g_boot_done || g_revoke_cursor >= kStaticMin || g_color_cursor >= kColorMin) return true;
    if (g_cl_check_started && !g_cl_hooked) return true;     // Random's Color row: the code check's verdict not acted on yet
    if (g_rs_mode != resend::Mode::Off) {                    // a fighter profile to ask for, or asked for
        std::lock_guard lk(g_alias_mx);
        if (g_rs.waiting() || g_rs.active(g_menu_open) || g_others_over || (g_rs_off && g_rs.idle())) return true;
    }
    return g_nsfw_apply || g_carrier_apply || g_rand_dirty.load() || g_save_check.load();
}

void tick(uint32_t ev) {
    g_game_thread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    if (g_slots.empty()) return;

    // ---- boot, once: every 30 frames until everything is in place (title screen, menus) ----
    if (!g_boot_done && g_frame - g_boot_last >= 30 && g_frame > 60) {
        g_boot_last = g_frame;
        own_refresh("boot");                      // the account's DriveTech first: the carriers follow it
        read_carriers();
        insert_colors();
        insert_select_ui();
        bool owned = give_ownership("boot");
        // Random: the numbers state.json kept that nobody knows go, once the costume table is known (before any draw is kept)
        static bool forgot = false;
        if (g_carriers_done && g_table_ok && !forgot) { forgot = true; rand_forget_unknown(); }
        if (owned && g_bc_done) rand_read_lists("boot");     // Random's pools (the carriers' records first: their colours)
        if (owned && g_carriers_done) safety_net();   // the carriers first: the save gets the right one
        g_boot_done = (g_bc_done && g_colors_done && g_ui_done && owned) || g_frame > 60 * 600;
        if (g_boot_done) logf("costumes: boot done (colours %d, records %d, ui %d, owned %d)",
                              g_bc_done, g_colors_done, g_ui_done, owned ? 1 : 0);
    }

    // ---- Random's Color row: hooked once the code check (R18) passed ----
    if (g_cl_check_started && !g_cl_hooked && g_cl_check.done()) {
        g_cl_hooked = true;
        g_cl_check.log_summary();
        Method* m = g_cl_check.method(0);
        if (g_cl_check.unique(0) && m && m->add_hook(pre_color_list, post_color_list, false))
            logf("costumes: Random's Color row named Random, the Color rows' colours followed (ColorInventory.GetColorList hooked)");
        else
            logf("costumes: ColorInventory.GetColorList %s: the Random outfit's one colour keeps the game's name for it, a Random "
                 "colour draws among the colours read for the Random outfit (else Color 1) and the Color Mod's entries",
                 m ? ("refused by the code check (R18, another method enters its code: " + g_cl_check.other_label(0) + ")").c_str() : "not found");
    }

    if (g_cl_hooked && !g_rs_hooked) {
        g_rs_hooked = true;
        std::string told;
        for (size_t i = 0; i < std::size(g_rs_ends); ++i) {
            OnlineEnd& e = g_rs_ends[i];
            const bool in = e.end && g_cl_check.unique(1 + i) && e.end->add_hook(pre_online_end, hook_post_pass, false);
            { std::lock_guard lk(g_alias_mx); e.on = in; }
            told += (told.empty() ? "" : ", ") + std::string(e.type) + (in ? " yes" : " NO");
        }
        logf("profile: the end of a set watched: %s (NO: nothing is asked after such a match, until another one ends)", told.c_str());
    }

    // ---- sweeps of stale ownership: a slice per frame, then never again ----
    if (g_revoke_cursor >= kStaticMin) revoke_slice();
    if (g_color_cursor >= kColorMin) color_cleanup_slice();

    // ---- NSFW outfits: settings.json read again (when it changed) at every screen that lists outfits, before the
    // ownership pass below (which then follows the new setting); applied once more below the Battle Settings work
    if ((ev & (EV_TITLE_END | EV_SELECT_START | EV_SELECT_END | EV_MENU_OPEN | EV_MENU_CLOSE))
        && read_nsfw_setting("settings.json changed"))
        g_nsfw_apply = true;

    // ---- ownership back after the title screen (login clears it, 1 slot seen 30/09), and at every
    // screen that lists outfits. (UIFlowTitle is also destroyed when a battle loads: one pass then.)
    // From there on, a slot whose outfit the game does not count as the player's is hidden.
    if (ev & (EV_TITLE_END | EV_SELECT_START | EV_MENU_OPEN)) {
        g_after_title = true;
        const char* why = (ev & EV_SELECT_START) ? "character select" : (ev & EV_MENU_OPEN) ? "Battle Settings" : "title screen left";
        give_ownership(why);
        rand_read_lists(why);                     // Random's pools: what the Costume rows list now
        own_refresh(why);                         // what the account really owns now (a purchase since): the network decision
    }

    // ---- Battle Settings ----
    // The open handler can run twice (CreatedObject and ShowedObject). A close counts only after an
    // open: the game calls HidObject on its way to other screens too (entering Versus), and a close
    // handled there reads DriveTech in the save and drops every intent (30/09).
    if (ev & (EV_MENU_OPEN | EV_MENU_CLOSE)) {
        std::lock_guard lk(g_alias_mx);
        if (ev & EV_MENU_OPEN) { g_menu_open = true; on_menu_open(); }
        if ((ev & EV_MENU_CLOSE) && g_menu_open) { put_back_swapped(); g_menu_open = false; on_menu_close(); safety_net(); }
    }
    if (ev & (EV_SELECT_START | EV_SELECT_END)) safety_net();
    if (ev & (EV_MENU_CLOSE | EV_SELECT_END))
        if (uint32_t d = g_list_drops.load(std::memory_order_relaxed); d != g_list_drops_logged) {
            logf("costumes: %s left out of the game's outfit lists (hidden): %u so far",
                 g_hidden_slots ? (g_nsfw_slots ? "NSFW outfits and outfits of costume_slots.ini" : "outfits of costume_slots.ini") : "NSFW outfits", d);
            g_list_drops_logged = d;
        }
    // A changed NSFW setting, outside Battle Settings: ownership at once (shown / hidden in the next list), and with the
    // setting off a choice of an NSFW outfit back to Outfit 1 (safety_net, drop_nsfw_choices)
    if (g_nsfw_apply && g_boot_done && !g_menu_open) {
        g_nsfw_apply = false;
        give_ownership("Display NSFW Outfits changed");
        rand_read_lists("Display NSFW Outfits changed");
        rand_nsfw_changed();                      // Random: a new round, a hidden draw made again (safety_net)
        safety_net();
    }
    // "Outfit Others See" changed, outside Battle Settings: every carrier decided again (the alias's hooks read it, under
    // their lock), the saves that hold the former carrier for a slot moved to the new one (safety_net, carrier::stale).
    // A fighter on screen keeps what it was built from; the files asked for with the former carrier are unloaded with it.
    if (g_carrier_apply && g_carriers_done && g_bc_done && !g_menu_open) {
        g_carrier_apply = false;
        // Random is another outfit after each set: only a profile sent then shows it. Any other choice: as settings.json says, off when missing
        read_title_settings();
        if (g_resend_profile != g_rs_mode) {
            if (g_resend_profile == resend::Mode::Off) g_rs_off = true;   // (the outfit chosen now is still sent, resend_tick)
            else {
                std::lock_guard lk(g_alias_mx);
                if (g_rs_mode == resend::Mode::Off) g_rs_book = {};       // (what was sent meanwhile was not followed)
                g_rs_mode = g_resend_profile;
                g_rs_off = false;
                resend_find();
            }
        } else g_rs_off = false;
        {
            std::lock_guard lk(g_alias_mx);
            for (int fid : g_fighters) set_carrier(fid);
        }
        logf("costumes: carriers now %s", carriers_text().c_str());
        safety_net();
        if (g_rs_mode != resend::Mode::Off) { std::lock_guard lk(g_alias_mx); g_rs.setting_changed(GetTickCount64()); }
    }
    // The network decision again (Wael 24/11/2026): after a battle was set up from a save that held a slot number or an outfit /
    // colour the network must not hold (desc_to_net, raw_request), and when the account's ownership was read again (own_refresh)
    if (g_save_check.load() && !g_menu_open) {
        g_save_check = false;
        safety_net();
    }

    // ---- "Outfit Others See" on Random: another outfit after an online set, before the profile is looked at ----
    others_next();

    // ---- the fighter profile asked for again, when it is on ----
    resend_tick(ev);

    // ---- online alias: it works in the hooks on the fighters' files (see "Online alias"), nothing here

    // ---- Random: the draws the hooks made, kept (state.json) ----
    if (g_rand_dirty.load()) save_state();
}

bool online() { return online_now(); }
bool select_active() { return select_screen_active(); }
bool training_built() {
    return g_built_mode.load(std::memory_order_relaxed) == 2 && !g_built_net.load(std::memory_order_relaxed)
           && g_built_requests.load(std::memory_order_relaxed) == g_fighter_requests.load(std::memory_order_relaxed);
}
// The description of the last load (the hooks keep numbers only): the one the fighters are built from, else the one a
// request of their files reads (request_desc's choice, without dropping anything: the hooks own that)
bool load_fighters(std::vector<LoadFighter>& out, const char** why) {
    std::lock_guard lk(g_alias_mx);
    Obj* desc = g_load_desc.load(std::memory_order_relaxed);
    if (why) *why = "fighters built from their description";
    if (!alive(desc)) {
        if (why) *why = "fighters' files asked for";
        Obj* map = g_load_map.load(std::memory_order_relaxed);
        if (g_reload_desc && map == g_reload_map && alive(g_reload_desc)) desc = g_reload_desc;
        else {
            desc = alive(map) ? get_obj(map, "m_desc") : nullptr;
            if (!alive(desc)) desc = battle_desc();
        }
    }
    DescInfo d;
    if (!read_desc(desc, d, false)) return false;
    for (auto& f : d.f) {
        auto dr = g_dressed.find(f.fd);                       // the alias: the slot worn over the carrier
        const int cos = dr != g_dressed.end() ? dr->second.slot : f.cos;
        const int side = d.net ? 0 : f.team;
        if (cos >= 0 && (side == 0 || side == 1)) out.push_back({ f.fid, cos, side });
    }
    return !out.empty();
}
bool replay_random_colour(int fighter, int costume, int& out_color, std::string& entry) {
    if (fighter <= 0 || costume < 0 || is_random(fighter, costume)) return false;
    std::lock_guard lk(g_alias_mx);
    // no colour known for that outfit (the game's table not read, its Color row never seen) and no entry: nothing to draw from,
    // the replay keeps the colour it recorded (never Color 1 for want of a list)
    if (rand_colours_of(fighter, costume).empty() && (!colormod::battle_ok() || colormod::entries(fighter, costume).empty())) {
        logf("[F%d] Random colour: no colour known for %s (the game's table not read, its Color row never seen): the replay keeps "
             "its own", fighter, rand_name(fighter, costume).c_str());
        return false;
    }
    const int v = rand_draw_colour(fighter, costume, nullptr, "a replay's colour set to Random in Replays > Settings", true);
    out_color = rnd::worn_colour(v);
    entry = rand_entry_id(fighter, costume, v);
    if (rnd::is_entry(v) && entry.empty())
        logf("[F%d] Random colour: the entry drawn for %s in a replay is gone: colour 02", fighter, rand_name(fighter, costume).c_str());
    return true;
}
bool replay_random(int fighter, int costume, int& out_costume, int& out_color, std::string& entry) {
    if (!is_random(fighter, costume)) return false;
    std::lock_guard lk(g_alias_mx);
    const rnd::Draw d = rand_draw(fighter, "a replay set to Random in Replays > Settings", nullptr, /*replay=*/true);
    if (!d.valid()) {
        logf("[F%d] Random: nothing to draw for a replay set to Random (no outfit of the pool allowed now): the replay keeps its own", fighter);
        return false;
    }
    out_costume = d.costume;
    out_color = rnd::worn_colour(d.color);
    entry = rand_entry_id(fighter, d.costume, d.color);
    if (rnd::is_entry(d.color) && entry.empty())
        logf("[F%d] Random: the entry drawn with %s in a replay is gone: colour 02", fighter, rand_name(fighter, d.costume).c_str());
    return true;
}
bool dressed_slot(Obj* fd, int fid, int& slot, int& color) {
    std::lock_guard lk(g_alias_mx);
    const Dressed* w = nullptr;
    if (auto it = g_dressed.find(fd); it != g_dressed.end()) w = &it->second;
    else
        for (auto& [o, d] : g_dressed)
            if (d.fid == fid && (!w || d.seq > w->seq) && game_holds(o)) w = &d;
    if (!w) return false;
    slot = w->slot;
    color = w->color;
    return true;
}
std::string worn_entry(int team, int fid, int costume, int color, bool& known) {
    known = false;
    if (color != 1) { known = colormod::available(); return {}; }   // an entry rides on colour 02 only
    {
        std::lock_guard lk(g_alias_mx);
        const int side = team + 1;
        if ((side == 1 || side == 2) && g_rand_req[side].fid == fid && g_rand_req[side].cos == costume && !g_rand_req[side].id.empty()) {
            known = true;
            return g_rand_req[side].id;
        }
    }
    return colormod::fighter_entry(fid, costume, known);   // (not under g_alias_mx: the Color Mod takes its own lock)
}
int battle_mode() {
    auto* desc = battle_desc();
    auto* rule = desc ? get_obj(desc, "Rule") : nullptr;
    auto* p = rule ? field_ptr(rule, "GameMode") : nullptr;
    return p ? *static_cast<uint8_t*>(p) : -1;
}
std::string slot_label(int fighter, int costume_no) {
    auto f = g_slot_of.find(fighter);
    if (f == g_slot_of.end()) return {};
    auto c = f->second.find(costume_no);
    return c == f->second.end() ? std::string() : g_slots[c->second].label;
}
int slot_by_name(int fighter, const std::string& name) {
    auto f = g_slot_of.find(fighter);
    if (f == g_slot_of.end() || name.empty()) return -1;
    // what a costume row shows: the label the loader wrote in the game's name file, or "Outfit VII" when it has none
    for (auto& [cos, i] : f->second) if (g_slots[i].name == name || outfit_display_matches(g_slots[i].label, name)) return cos;
    return -1;
}

// The Color Mod's Random value (colormod/include/sf6colormod_entries.h, SF6Slots_RandomColourFn): every outfit of a character
// this plugin manages but its Random outfit (whose one colour is Random already), while the battles' loads are hooked (the
// draws are made there); the game's word for Random
int random_colour(int fighter, int costume, char* word, int cap) {
    if (fighter <= 0 || costume < 0 || !g_draw_hooks.load(std::memory_order_relaxed) || !g_slot_of.count(fighter) || is_random(fighter, costume))
        return 0;
    if (word && cap > 0) std::snprintf(word, static_cast<size_t>(cap), "%s", words::game(words::G::Random).c_str());
    return 1;
}

// The training popup confirmed on Random where the game reloads nothing (colormod/include/sf6colormod_entries.h,
// SF6Slots_RandomNowFn): a colour of that outfit's round now, as a battle load draws one. An entry: dressed by the Color Mod on
// that side (its battle scope), the side wears 02; a game colour: worn in place by the Color Mod, an entry asked before for that
// side is over. -1: not drawn here (the Random outfit needs its files: the game reloads for it).
int random_now(int side, int fighter, int costume) {
    if ((side != 1 && side != 2) || fighter <= 0 || costume < 0 || !g_draw_hooks.load(std::memory_order_relaxed) ||
        !g_slot_of.count(fighter) || is_random(fighter, costume))
        return -1;
    std::lock_guard lk(g_alias_mx);
    // the colours (as worn) the other side's fighters of that fighter and outfit wear: not drawn (the game's rule: no mirror in one
    // colour; an entry is 02)
    std::vector<int> taken;
    if (Obj* desc = battle_desc()) {
        Obj* teams = get_obj(desc, "Teams");
        for (int t = 0, nt = list_count(teams); t < nt; ++t) {
            if (t == side - 1) continue;
            Obj* fs = get_obj(list_item(teams, t), "Fighters");
            for (int i = 0, nf = list_count(fs); i < nf; ++i) {
                Obj* f = list_item(fs, i);
                int32_t fid = 0, cos = -1, col = -1;
                if (!f || !get_i32(f, "FighterId", fid) || fid != fighter || !get_i32(f, "Costume", cos) || cos != costume || !get_i32(f, "Color", col)) continue;
                taken.push_back(col == kColourModP2 ? rnd::kEntryCarrier : col);
            }
        }
    }
    const rnd::Allowed ok = taken.empty() ? rnd::Allowed()
                                          : rnd::Allowed([&taken](int c) { return !rnd::has(taken, rnd::worn_colour(c)); });
    const int v = rand_draw_colour(fighter, costume, ok, "the training popup: Random chosen, worn now");
    g_sel_colour[side] = { fighter, costume, v };   // a reload of this battle keeps it
    if (rnd::is_entry(v)) {
        rand_wear_entry(side, fighter, costume, v, "the training popup");
        return rnd::kEntryCarrier;
    }
    if (g_rand_req[side].fid >= 0) {
        colormod::clear(SF6CM_SCOPE_BATTLE_P1 + side - 1);
        g_rand_req[side] = RandReq{};
    }
    return v;
}

} // namespace slots::costumes

// The Slotsloader Manager offers Outfit 2, 3 and 4 for "online_outfit" only when the installed plugin holds this text
// (docs/MANAGER_CONTRACT.md): an older one takes them as Outfit 1
extern "C" __declspec(dllexport) const char SF6Slots_OthersSee[] = "SF6-OTHERS-SEE-OUTFITS-2";

// Asked by the Color Mod at each Color row it fills (any thread, no game call): see random_colour above
extern "C" __declspec(dllexport) int SF6Slots_RandomColour(int fighter, int costume, char* word, int cap) {
    try { return slots::costumes::random_colour(fighter, costume, word, cap); } catch (...) { return 0; }
}
// Asked by the Color Mod when the training popup is confirmed on Random with no reload (any thread): see random_now above
extern "C" __declspec(dllexport) int SF6Slots_RandomNow(int side, int fighter, int costume) {
    try { return slots::costumes::random_now(side, fighter, costume); } catch (...) { return -1; }
}
