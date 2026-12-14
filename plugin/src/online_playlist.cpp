// SF6 Slots -- Battle Settings > Others > Online Music: one more value per non-empty Music Player playlist (Wael 08/12).
//
// The game's row is a spin (app.UIPartsSpin, mArrSpin[0] of app.UIPartsMatchingSettingBattle) whose range and text come from the
// text list of its child 0 (app.UIPartsTextList._textList, read 08/12: adding two texts made the presses loop over 6 values and
// the row show them). Ours are appended there as "Playlist" / "Playlist n" (n = the Music Player's page, 1 to 5). The game's
// result is the spin index + 1 (SystemSaveData.MatchingSelectBgm, app.SelectBgm 1..4): while one of ours is shown the save is put
// back to 1 (Self) at once, so the save never holds an invalid value; our choice is online_playlist.json { "page": n }.
// In an online battle (replay_music.cpp's loadBgmPrefab scope) the copy of the local player's list (Player1 or Player2 side) gets that page's tracks; the save's own
// lists are never written. Only game track numbers are used.
#include "online_playlist.hpp"
#include "online_playlist_logic.hpp"
#include "replay_music.hpp"
#include "slots.hpp"
#include "slots_ui.hpp"
#include "words.hpp"

namespace slots::onlineplaylist {
namespace {

constexpr const char* kFile = "reframework/data/SF6_CostumeSlots_data/online_playlist.json";

bool g_init = false, g_file_read = false, g_file_broken = false;
int g_page = 0;                       // the file's choice
int g_written = -1;
TD* t_param = nullptr;
Method* m_active = nullptr;
Obj* g_seen = nullptr;                // the screen's param, once set up
int g_tick = 0, g_refresh = 0, g_wait = 0;
std::vector<Playlist> g_use;
int g_applied = -2;                   // page of the list given to the swap (-1 = none)

void init() {
    g_init = true;
    auto* tdb = api().tdb();
    t_param = tdb->find_type("app.UIFlowMatchingSetting.Param");
    TD* fm = tdb->find_type("app.UIFlowManager");
    m_active = fm ? method_of(fm, "Active", 1) : nullptr;
    if (!t_param || !m_active) logf("online playlist: the game's Battle Settings screen not found (game update?): no Playlist value");
}

void load_file() {
    g_file_read = true;
    const std::string text = read_file(kFile, 4096);
    bool ok = true;
    g_page = parse_page(text, ok);
    g_file_broken = !ok;
    logf("online playlist: %s %s: page %d", kFile, text.empty() ? "not there" : ok ? "read" : "UNREADABLE (kept as it is)", g_page);
}

void set_page(int page) {
    if (page == g_page && g_written == page) return;
    g_page = page;
    if (g_file_broken) return;
    if (write_file(kFile, write_page(page))) { g_written = page; logf("online playlist: choice saved: page %d", page); }
}

// The Music Player's saved pages: UInt32[30] each, 0 = empty slot
std::vector<Playlist> read_playlists(Obj* save_data) {
    std::vector<Playlist> all;
    Obj* mp = save_data ? get_obj(save_data, "MusicPlayerSaveData") : nullptr;
    Obj* pages = mp ? get_obj(mp, "Pages") : nullptr;
    const Ret len = pages ? call(pages, "get_Length") : Ret{};
    const int n = pages && !len.exception_thrown ? static_cast<int>(len.dword) : 0;
    for (int i = 0; i < n && i < 5; ++i) {
        Obj* pg = call_obj(pages, "Get", { arg_i32(i) });
        Obj* bl = alive(pg) ? get_obj(pg, "BgmList") : nullptr;
        const Ret bn = bl ? call(bl, "get_Length") : Ret{};
        Playlist p; p.page = i + 1;
        for (int k = 0, m = bl && !bn.exception_thrown ? static_cast<int>(bn.dword) : 0; k < m; ++k) {
            const Ret v = call(bl, "Get", { arg_i32(k) });
            if (!v.exception_thrown && v.dword) p.tracks.push_back(static_cast<uint32_t>(v.dword));
        }
        all.push_back(std::move(p));
    }
    return all;
}

std::string numbered(int page) { return words::trf(words::W::OnlinePlaylistN, { std::to_string(page) }); }
std::string label_of(int index) { return label(index, g_use, words::tr(words::W::OnlinePlaylist), numbered); }

// A field by its name, else as an auto-property's backing field
Obj* field_obj(Obj* o, const char* name) {
    if (Obj* r = get_obj(o, name)) return r;
    return get_obj(o, (std::string("<") + name + ">k__BackingField").c_str());
}

Obj* find_param() {
    auto* fm = api().get_managed_singleton("app.UIFlowManager");
    Obj* hs = fm ? get_obj(fm, "_Handles") : nullptr;
    for (int i = 0, n = list_count(hs); i < n; ++i) {
        Obj* h = list_item(hs, i);
        Obj* p = h ? get_obj(h, "<Param>k__BackingField") : nullptr;
        if (!p || p->get_type_definition() != t_param) continue;
        const Ret r = call(m_active, nullptr, { arg_obj(h) });
        if (!r.exception_thrown && (r.dword & 0xFF)) return p;
    }
    return nullptr;
}

int32_t save_bgm(Obj* data) { int32_t v = 0; get_i32(data, "MatchingSelectBgm", v); return v; }

// The list for the online swap: ours only when the save holds Self and the file names a playlist that has tracks
void apply_swap(Obj* data) {
    int page = 0;
    std::vector<uint32_t> tracks;
    if (g_page > 0 && save_bgm(data) == kOurSaved) {
        for (const Playlist& p : usable(read_playlists(data))) if (p.page == g_page) { page = p.page; tracks = p.tracks; }
    }
    if (page == g_applied) return;
    g_applied = page;
    logf("online playlist: swap %s", page ? ("page " + std::to_string(page) + ", " + std::to_string(tracks.size()) + " track(s)").c_str() : "off");
    replaymusic::set_online_list(std::move(tracks));
}

void screen(Obj* p, Obj* data) {
    Obj* msb = field_obj(p, "MatchingSettingBattle");
    if (!alive(msb)) { if (g_seen != p && g_wait++ % 60 == 0) logf("online playlist: Battle Settings up, its row part not built yet"); return; }
    Obj* spins = field_obj(msb, "mArrSpin");
    Obj* spin = spins ? call_obj(spins, "get_Item", { arg_i32(0) }) : nullptr;
    Obj* tl = alive(spin) ? call_obj(spin, "GetChild", { arg_i32(0) }) : nullptr;
    Obj* texts = alive(tl) ? field_obj(tl, "_textList") : nullptr;
    if (!alive(texts)) {
        if (g_seen != p) logf("online playlist: the row's text list not found (game update?): msb %p spins %p [%s] spin %p [%s] child %p [%s]", (void*)msb, (void*)spins,
                              spins ? type_name(spins).c_str() : "", (void*)spin, alive(spin) ? type_name(spin).c_str() : "", (void*)tl, alive(tl) ? type_name(tl).c_str() : "");
        g_seen = p;
        return;
    }
    if (g_seen != p) {
        g_seen = p;
        g_use = usable(read_playlists(data));
        if (!g_file_read) load_file();
        const int have = list_count(texts);
        logf("online playlist: Battle Settings up, row has %d values, %zu playlist(s) with tracks", have, g_use.size());
        if (have == kGameValues) {
            for (size_t i = 0; i < g_use.size(); ++i) {
                const std::string t = label_of(kGameValues + static_cast<int>(i));
                Method* add = method_of(texts->get_type_definition(), "Add", 1);
                call(add, texts, { arg_obj(new_string(t)) });
            }
            const int idx = index_for(g_page, save_bgm(data), g_use);
            if (is_ours(idx)) {
                call(msb, "SetSpin", { arg_i32(0), arg_i32(idx) });
                call(tl, "SetFocusIndex", { arg_i32(idx) });
                logf("online playlist: row set to value %d (%s)", idx, label_of(idx).c_str());
            }
        }
    }
    const Ret sp = call(msb, "GetSpin", { arg_i32(0) });
    if (sp.exception_thrown) return;
    const int idx = static_cast<int>(sp.dword);
    if (is_ours(idx)) {
        if (save_bgm(data) != kOurSaved) set_i32(data, "MatchingSelectBgm", kOurSaved);
        Obj* tb = field_obj(p, "TextBgm");
        if (alive(tb)) ui::set_text(tb, label_of(idx).c_str());
    }
    const int page = page_for(idx, g_use);
    if (page != g_page) set_page(page);
}

}  // namespace

void frame() {
    if (!g_init) init();
    if (!t_param || !m_active) return;
    if (++g_tick % 3) return;
    try {
        auto* sm = api().get_managed_singleton("app.SystemSaveManager");
        bool ok = false;
        const bool loaded = sm && call_bool(sm, "get_Loaded", {}, &ok) && ok;
        if (!loaded) return;
        Obj* data = get_obj(sm, "Data");
        if (!alive(data)) return;
        if (!g_file_read) load_file();
        Obj* p = find_param();
        if (p) { screen(p, data); g_refresh = 0; }
        else {
            const bool left = g_seen != nullptr;
            g_seen = nullptr;
            if (left || g_refresh++ % 100 == 0) apply_swap(data);     // after the screen, then now and then (the playlists may change)
        }
    } catch (...) { logf("online playlist: EXCEPTION"); }
}

}  // namespace slots::onlineplaylist
