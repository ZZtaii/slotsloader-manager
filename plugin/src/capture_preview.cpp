// SF6 Slots — the 3D fighter preview: Battle Settings' fighter capture room, borrowed (capture_preview.hpp: its owners).
//
// The CFN scene's app.worldtour.CaptureRoomObserver has the capture room scenes of every kind registered, Battle Settings'
// fighter room included (type 5, product/content/gui/CaptureRoom/CaptureRoom_BattleSettingFighter). The way the game's
// UIPartsBattleSettingFighterCapture shows a fighter (its SetupCaptureRoom / ResetCapture, read 05/11):
// DeactivateCaptureRoom(5, "") then RequestLoadCaptureRoom(5, [RequestFighterData(fighter, costume, colour, near)], null,
// ""); once the room's controller is set up, controller.Activate("", false, false). The room's camera draws into
// Product/GUI/menu/ui91000/ui91060/RTT_MatchingFighterSetting.rtex (Battle Settings' preview texture): a holder of that
// render target shown on one of our texture copies shows the model. Never CaptureRoomParamBase.ChangeMainCamera: called
// from the Replays menu it left the main menu's rendering broken (05/11).
// A colour change only: the room's fighter is recoloured in place, CaptureRoomFighter.UpdateFighterColor(colour), the
// way the game's own page previews a colour (moving over its colour boxes, the room's controller and fighter stay the same
// objects, state 6, its ColorId field untouched; the call recolours that same fighter at once: read 05/11). A colour the
// fighter has no data for (IsExistColorData false) falls back to a new room.
// A change of fighter / outfit: the room given back, and asked again only once it is really gone (no
// type-5 controller left, about 6 frames), after the choice held still for kSettle frames. Asked in the frame it was given
// back (as the game's own SetupCaptureRoom does), the old room's controller was reused while its deactivation was still
// under way: the new fighter loaded right (Luke VisualId 1, folder esf002v01, Outfit 2's meshes esf002_002_*) but the
// page kept showing Outfit 1, the render target no longer refreshed by the room's camera (Wael 05/11; the same outfit
// asked in a fresh room drew right). Shown only once the room's fighter is the one asked (fighter, VisualId = the costume
// number, colour as loaded: true of every outfit seen, game and Slots Loader) and ready (CurrentState 6) for kShowAfter frames;
// nothing meanwhile and whenever anything fails (kTries failures: no model for the rest of the session, per owner). Given
// back when the owner's screen goes (its stop) and when it wants no fighter: no room nor fighter left behind.
// Moved from replay_tab.cpp (Replays > Settings, released and validated) unchanged but for the owner: each log line starts with
// the owner's words ("replay tab: 3D preview ...", "training popup: 3D preview ...").
#include "capture_preview.hpp"
#include "slots_ui.hpp"
#include "colormod_link.hpp"
#include "replay_logic.hpp"

namespace slots::capture {
namespace {

constexpr int kRoomType = 5;                      // app.worldtour.CaptureRoomObserver.CaptureRoomType.BattleSettingFighter
constexpr int kStateReady = 6;                    // app.worldtour.CaptureRoomFighter.State when drawn in Battle Settings
constexpr uint32_t kSettle = 15, kShowAfter = 8, kTimeout = 600, kPollEvery = 5;
constexpr uint32_t kDrainMax = 300;               // frames a given-back room may take to go before we ask anyway (logged)
constexpr uint32_t kStale = 120;                  // an owner silent this long has lost the room to another's claim
constexpr int kTries = 3;
constexpr int kOwners = 3;
const char* const kRtt = "Product/GUI/menu/ui91000/ui91060/RTT_MatchingFighterSetting.rtex";

// cm: a Color Mod entry's id on colour 1 ("" = the game colour): asked of the Color Mod (scope 1), which dresses this room's
// fighter with exactly it, not with its own Fighter Settings choice (colormod_link.hpp)
struct Want {
    int fid = 0, cos = 0, col = 0;
    std::string cm;
    bool operator==(const Want& o) const { return fid == o.fid && cos == o.cos && col == o.col && cm == o.cm; }
};
bool g_types_off = false;                         // the types or methods are missing: no room for anyone
bool g_off[kOwners] = {};                         // given up for the session by that owner (kTries failures)
int g_fails[kOwners] = {};
bool g_ready_types = false;
Method *m_request = nullptr, *m_deactivate = nullptr, *m_activate = nullptr, *m_list_add = nullptr, *m_list_ctor = nullptr;
Method *m_recolor = nullptr, *m_has_color = nullptr;   // CaptureRoomFighter.UpdateFighterColor / IsExistColorData
TD *t_list = nullptr, *t_req = nullptr, *t_ctrl = nullptr, *t_obs = nullptr;
Owner g_owner = kNobody;                          // who holds the room
uint32_t g_owner_seen = 0;                        // the frame its owner last wanted or drove it
Owner g_cur = kReplays;                           // the caller now: whose words the log lines carry
int g_color_now = 0;                              // the colour the room's fighter shows (loaded, then recoloured)
std::string g_cm_now;                             // the Color Mod entry it shows ("" = the game colour)
// What the room's fighter wears, asked of the Color Mod before the game dresses it (its SetupColor): the entry, or the
// game's own colours
void ask_colormod(const Want& w) { colormod::request(SF6CM_SCOPE_PREVIEW, w.fid, w.cos, w.cm); }
Obj* g_rtt = nullptr;                             // RenderTargetTextureResourceHolder, held for the session
Want g_want, g_asked;                             // what the owner shows; what the room was asked for
uint32_t g_want_since = 0, g_asked_at = 0, g_ready_since = 0, g_poll_at = 0;
bool g_room = false;                              // a room of ours is asked or up
bool g_draining = false;                          // a room given back, not gone yet: no new request meanwhile
uint32_t g_drain_since = 0;
bool g_activated = false, g_ready = false;
Obj* g_ctrl = nullptr;                            // the room's controller once found (checked alive before each use)
Obj *g_list = nullptr, *g_req = nullptr;          // our request objects, held until the next request
uint32_t g_requests = 0;

const char* T() { return g_cur == kPopup ? "training popup: 3D preview" : "replay tab: 3D preview"; }
const char* name_of(Owner o) { return o == kPopup ? "Training popup" : o == kReplays ? "Replays tab" : "nobody"; }
bool given_up(Owner who) { return g_types_off || g_off[who]; }
void fail(Owner who, const char* what) {
    if (++g_fails[who] >= kTries) { g_off[who] = true; logf("%s off for the session (%d %s)", T(), g_fails[who], what); }
}

bool types() {
    if (g_ready_types) return true;
    if (g_types_off) return false;
    auto* tdb = api().tdb();
    t_obs = tdb->find_type("app.worldtour.CaptureRoomObserver");
    t_ctrl = tdb->find_type("app.worldtour.CaptureRoomController");
    t_req = tdb->find_type("app.worldtour.CaptureRoomObserver.RequestFighterData");
    t_list = tdb->find_type("System.Collections.Generic.List`1<app.worldtour.CaptureRoomObserver.RequestObjDataBase>");
    m_request = t_obs ? method_of(t_obs, "RequestLoadCaptureRoom", 4) : nullptr;
    m_deactivate = t_obs ? method_of(t_obs, "DeactivateCaptureRoom", 2) : nullptr;
    m_activate = t_ctrl ? t_ctrl->find_method("Activate(System.String, System.Boolean, System.Boolean)") : nullptr;
    if (!m_activate && t_ctrl) m_activate = method_of(t_ctrl, "Activate", 3);
    m_list_add = t_list ? method_of(t_list, "Add", 1) : nullptr;
    m_list_ctor = t_list ? t_list->find_method(".ctor(System.Int32)") : nullptr;
    if (TD* t_f = tdb->find_type("app.worldtour.CaptureRoomFighter")) {   // optional: without them, a colour change reloads
        m_recolor = method_of(t_f, "UpdateFighterColor", 1);
        m_has_color = method_of(t_f, "IsExistColorData", 1);
    }
    g_ready_types = t_obs && t_ctrl && t_req && t_list && m_request && m_deactivate && m_activate && m_list_add && m_list_ctor;
    if (!g_ready_types) {
        g_types_off = true;
        logf("%s off (capture room types or methods missing: observer %d controller %d request %d list %d, "
             "methods %d %d %d %d %d)", T(), t_obs != nullptr, t_ctrl != nullptr, t_req != nullptr, t_list != nullptr, m_request != nullptr,
             m_deactivate != nullptr, m_activate != nullptr, m_list_add != nullptr, m_list_ctor != nullptr);
    }
    return g_ready_types;
}

Obj* observer() {
    Obj* list = find_components(t_obs);
    return list_count(list) > 0 ? list_item(list, 0) : nullptr;
}
Obj* find_controller() {
    Obj* list = find_components(t_ctrl);
    for (int i = 0, n = list_count(list); i < n; ++i) {
        Obj* c = list_item(list, i);
        int32_t t = -1;
        if (c && get_i32(c, "<RoomType>k__BackingField", t) && t == kRoomType) return c;
    }
    return nullptr;
}

void drop_request_objects() {
    if (g_req) { g_req->release(); g_req = nullptr; }
    if (g_list) { g_list->release(); g_list = nullptr; }
}
// DeactivateCaptureRoom(5, ""): the room and its fighter go
void give_back(const char* why) {
    if (!g_room) return;
    g_room = false;
    g_ready = false;
    g_activated = false;
    g_ctrl = nullptr;
    if (Obj* obs = observer()) {
        Obj* empty = new_string("");
        if (empty) empty->add_ref();
        call(m_deactivate, obs, { arg_i32(kRoomType), arg_obj(empty) });
        if (empty) empty->release();
    }
    drop_request_objects();
    g_draining = true;
    g_drain_since = g_frame;
    logf("%s room given back (%s)", T(), why);
}
// The room given back is gone (no type-5 controller left); polled every kPollEvery frames
bool drained() {
    if (!g_draining) return true;
    if (g_frame - g_poll_at < kPollEvery) return false;
    g_poll_at = g_frame;
    if (!find_controller()) {
        g_draining = false;
        logf("%s room gone, %u frames after it was given back", T(), g_frame - g_drain_since);
        return true;
    }
    if (g_frame - g_drain_since > kDrainMax) {
        g_draining = false;
        logf("%s: the room given back is still there after %u frames: asked again anyway", T(), kDrainMax);
        return true;
    }
    return false;
}
// RequestLoadCaptureRoom(5, [RequestFighterData], null, "")
bool ask(const Want& w) {
    Obj* obs = observer();
    if (!obs) { logf("%s: no capture room observer in this scene", T()); return false; }
    Obj* list = t_list->create_instance(0);
    if (!list) list = t_list->create_instance(1);
    bool owned = false;                           // a copy from the core comes with our reference already
    if (!list) {
        // a copy of an existing list of that type (a capture controller's), given its own array by .ctor(Int32)
        Obj* cl = find_components(t_ctrl);
        for (int i = 0, n = list_count(cl); i < n && !list; ++i)
            if (Obj* src = get_obj(list_item(cl, i), "RequestObjDatas")) { list = ui::clone(src); owned = list != nullptr; }
    }
    if (!list) {
        // no capture controller in the scene (Training: the observer alone, read 01/12): a copy of the observer's own
        // CurrentProcessingDataList. No generic list can be created from outside (create_instance and Activator give nothing
        // for any List<T>, the type has no runtime type: read 01/12); the copy is a list object of another element type,
        // but .ctor(Int32) below is List<RequestObjDataBase>'s own and gives it a RequestObjDataBase[] array (read 01/12:
        // _items app.worldtour.CaptureRoomObserver.RequestObjDataBase[] of 4, the source list untouched), which is all the
        // game's code reads of it.
        if (Obj* src = get_obj(obs, "CurrentProcessingDataList")) { list = ui::clone(src); owned = list != nullptr; }
        static bool said = false;
        if (!said) { said = true; logf("%s: no capture controller to copy a request list from: %s", T(), list ? "a copy of the observer's processing list, given its own request array" : "and the observer's list could not be copied"); }
    }
    Obj* req = t_req->create_instance(1);
    if (!list || !req) {
        if (list && owned) list->release();
        logf("%s: request objects not made (list %p, request %p)", T(), (void*)list, (void*)req);
        return false;
    }
    if (!owned) list->add_ref();
    req->add_ref();
    call(m_list_ctor, list, { arg_i32(4) });
    set_i32(req, "FighterID", w.fid);
    set_i32(req, "CostumeID", w.cos);
    set_i32(req, "ColorId", w.col);
    set_bool(req, "IsNear", false);
    call(m_list_add, list, { arg_obj(req) });
    if (list_count(list) != 1) { req->release(); list->release(); logf("%s: request list refused the fighter", T()); return false; }
    Obj* empty = new_string("");
    if (empty) empty->add_ref();
    ask_colormod(w);                              // before the room dresses its fighter
    const auto r = call(m_request, obs, { arg_i32(kRoomType), arg_obj(list), nullptr, arg_obj(empty) });
    if (empty) empty->release();
    if (r.exception_thrown) { req->release(); list->release(); logf("%s: the request threw", T()); return false; }
    drop_request_objects();
    g_list = list;
    g_req = req;
    g_room = true;
    g_asked = w;
    g_color_now = w.col;
    g_cm_now = w.cm;
    g_asked_at = g_frame;
    g_activated = false;
    g_ready = false;
    g_ctrl = nullptr;
    ++g_requests;
    return true;
}

// The room's fighter (app.worldtour.CaptureRoomFighter), nullptr while there is none
Obj* room_fighter(Obj* ctrl) {
    Obj* oc = ctrl ? get_obj(ctrl, "ObjectCtrl") : nullptr;
    Obj* mo = oc ? get_obj(oc, "ManageObjects") : nullptr;
    if (list_count(mo) < 1) return nullptr;
    Obj* f = list_item(mo, 0);
    return alive(f) ? f : nullptr;
}
// The fighter recoloured in place (the game's way); false: not possible (no method, no data for that colour)
bool recolor(int col) {
    Obj* f = (m_recolor && m_has_color && g_ctrl && alive(g_ctrl)) ? room_fighter(g_ctrl) : nullptr;
    if (!f) return false;
    auto has = call(m_has_color, f, { arg_i32(col) });
    if (has.exception_thrown || !(has.byte & 1)) return false;
    return !call(m_recolor, f, { arg_i32(col) }).exception_thrown;
}

// The room's fighter: the one asked, and how far it is; `model` = its model's first mesh (for the log)
bool fighter_state(Obj* ctrl, int* fid, int* col, int* vis, int* state, std::string* model) {
    Obj* f = room_fighter(ctrl);
    if (!f) return false;
    get_i32(f, "<FighterId>k__BackingField", *fid);
    get_i32(f, "<ColorId>k__BackingField", *col);
    get_i32(f, "<VisualId>k__BackingField", *vis);
    get_i32(f, "CurrentState", *state);
    model->clear();
    if (Obj* fp = get_obj(f, "FighterFolderPaths"); fp && list_count(fp) > 0) *model = str(list_item(fp, 0));
    return true;
}

// The room as nobody's: what it shows given back, the Color Mod's preview request gone
void release(const char* why) {
    give_back(why);
    colormod::clear(SF6CM_SCOPE_PREVIEW);         // the room's fighter is the Color Mod's again (Battle Settings' preview)
    g_want = Want{};
    g_ready_since = 0;
    g_owner = kNobody;
}

}  // namespace

bool claim(Owner who) {
    if (who != kReplays && who != kPopup) return false;
    if (g_owner == who) { g_owner_seen = g_frame; return true; }
    if (g_owner != kNobody) {
        if (g_frame - g_owner_seen <= kStale) return false;
        // its owner stopped following it (its screen went without a stop): given back, then handed over
        const Owner old = g_owner;
        g_cur = old;
        logf("%s: the room taken over by the %s (the %s did not follow it for %u frames)", T(), name_of(who), name_of(old),
             g_frame - g_owner_seen);
        release("handed over");
    }
    g_cur = who;
    g_owner = who;
    g_owner_seen = g_frame;
    g_want = Want{};
    g_ready_since = 0;
    return true;
}

Owner owner() { return g_owner; }

// `who` shows this fighter in this outfit, colour and Color Mod entry (fid 0: nothing)
void want(Owner who, int fid, int cos, int col, const std::string& cm) {
    if (!claim(who)) return;
    g_cur = who;
    Want w{ fid, cos, col, cm };
    if (!(w == g_want)) { g_want = w; g_want_since = g_frame; }
}

// Every frame while the owner's screen is up: the room follows the wanted fighter
void frame(Owner who) {
    if (g_owner != who) return;
    g_owner_seen = g_frame;
    g_cur = who;
    if (given_up(who) || !types()) return;
    if (!g_want.fid) { give_back("no fighter"); drained(); return; }
    // a colour change only, the room ready: the same fighter recoloured at once (no reload); otherwise (another fighter or
    // outfit, or a colour that cannot be applied in place) ask again once the choice held still and the room given back
    // is gone
    // (a Color Mod entry: the Color Mod asked first, then the same recolouring makes the game dress the fighter again)
    const bool same_outfit = g_room && g_asked.fid == g_want.fid && g_asked.cos == g_want.cos;
    if (same_outfit && g_ready && (g_color_now != g_want.col || g_cm_now != g_want.cm)) {
        ask_colormod(g_want);
        // the same colour, another Color Mod entry (or the game's 02 again): through colour 01 and back in the same frame,
        // so that the game dresses the fighter again (a fresh SetupColor) and the Color Mod applies the new request
        if (g_color_now == g_want.col) recolor(g_want.col == 0 ? replay::kColorModCarrier : 0);
        if (recolor(g_want.col)) {
            logf("%s recoloured in place: fighter %d costume %d colour %d -> %d%s", T(), g_want.fid, g_want.cos, g_color_now,
                 g_want.col, g_want.cm.empty() ? "" : (" (Color Mod " + g_want.cm + ")").c_str());
            g_color_now = g_want.col;
            g_cm_now = g_want.cm;
        } else {
            logf("%s: colour %d not applicable in place: a new room", T(), g_want.col);
            g_asked.col = -1;                     // makes the room be asked again below
        }
    }
    const bool reload = !g_room || g_asked.fid != g_want.fid || g_asked.cos != g_want.cos || g_asked.col < 0;
    if (reload && g_frame - g_want_since >= kSettle) {
        if (g_room) give_back("another fighter / outfit");
        if (!drained()) return;
        if (!ask(g_want)) {
            fail(who, "failed requests");
            g_want_since = g_frame;               // tried again after kSettle
            return;
        }
        logf("%s asked: fighter %d costume %d colour %d (request %u)", T(), g_want.fid, g_want.cos, g_want.col, g_requests);
    }
    if (!g_room) return;
    if (g_ctrl && !alive(g_ctrl)) g_ctrl = nullptr;
    if (!g_ctrl && (g_frame - g_poll_at >= kPollEvery)) { g_poll_at = g_frame; g_ctrl = find_controller(); }
    if (!g_ctrl) {
        if (g_frame - g_asked_at > kTimeout) {
            logf("%s: no room %u frames after the request", T(), kTimeout);
            give_back("no room");
            fail(who, "failures");
        }
        return;
    }
    bool setup = false;
    get_bool(g_ctrl, "<IsSetUpEnd>k__BackingField", setup);
    if (setup && !g_activated) {
        g_activated = true;
        Obj* empty = new_string("");
        if (empty) empty->add_ref();
        call(m_activate, g_ctrl, { arg_obj(empty), arg_bool(false), arg_bool(false) });
        if (empty) empty->release();
    }
    int fid = 0, col = -1, vis = -1, state = -1;
    std::string model;
    const bool has = fighter_state(g_ctrl, &fid, &col, &vis, &state, &model);
    const bool now = has && fid == g_asked.fid && vis == g_asked.cos && (col == g_asked.col || g_asked.col < 0) && state == kStateReady &&
                     g_activated;
    if (now && !g_ready) {
        if (!g_ready_since) g_ready_since = g_frame;
        if (g_frame - g_ready_since >= kShowAfter) {
            g_ready = true;
            g_fails[who] = 0;
            logf("%s ready: fighter %d visual %d colour %d, model %s, %u frames after the request", T(), fid, vis, col,
                 model.c_str(), g_frame - g_asked_at);
        }
    } else if (!now) {
        g_ready_since = 0;
        if (g_ready) logf("%s lost its model (fighter %d state %d)", T(), fid, state);
        g_ready = false;
        if (g_frame - g_asked_at > kTimeout && has) {
            logf("%s: no right model %u frames after the request (fighter %d visual %d colour %d state %d, model "
                 "%s)", T(), kTimeout, fid, vis, col, state, model.c_str());
            give_back("model not right");
            fail(who, "failures");
        }
    }
}

// The model shows exactly what the owner wants
bool showing(Owner who) {
    return g_owner == who && !given_up(who) && g_ready && g_asked.fid == g_want.fid && g_asked.cos == g_want.cos && g_asked.col >= 0 &&
           g_color_now == g_want.col && g_cm_now == g_want.cm;
}

Obj* fighter(Owner who) {
    if (g_owner != who || !g_room || !g_ctrl || !alive(g_ctrl)) return nullptr;
    return room_fighter(g_ctrl);
}

void stop(Owner who, const char* why) {
    if (g_owner != who && g_owner != kNobody) return;   // the room is another's: nothing of it touched
    g_cur = who;
    release(why);
}

Obj* rtt() {
    if (g_rtt) return g_rtt;
    auto* rm = api().resource_manager();
    auto* res = rm ? rm->create_resource("via.render.RenderTargetTextureResource", kRtt) : nullptr;
    if (!res) return nullptr;
    res->add_ref();
    auto fn = api().sdk()->resource->create_holder;
    Obj* h = fn ? reinterpret_cast<Obj*>(fn(reinterpret_cast<REFrameworkResourceHandle>(res), "via.render.RenderTargetTextureResourceHolder")) : nullptr;
    res->release();
    if (h) h->add_ref();
    g_rtt = h;
    return g_rtt;
}

}  // namespace slots::capture
