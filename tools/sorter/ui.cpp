// SF6 OVERDRIVE MANAGER -- the window, drawn like Street Fighter 6's own menus (Battle Settings: the page header with its thin line,
// the bevelled dark rows, the white / blue selected row, the value control with its arrows, the summary panel at the right,
// the key hints at the bottom). Everything is drawn with shapes and colours (Direct2D) and Bahnschrift (DirectWrite, shipped
// with Windows): no asset of the game. The window has no Windows title bar: the page header is its title bar (drag, minimise,
// close), the borders resize it, DWM gives it its shadow. Per-monitor DPI aware: everything is laid out in DIPs.
//
// Threads: the window's thread draws and handles input; one worker classifies and copies, one item at a time (the loaders'
// code it runs keeps its state in globals); one more reads the mods' pictures (pictures.cpp), an archive never at the same
// time as the worker. --shot does the same work in line, renders into a WIC bitmap and never makes a window.

#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <dwmapi.h>
#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <dwrite_1.h>
#include <wincodec.h>
#include <tlhelp32.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <thread>

#include "costume_show.hpp"
#include "crash_report.hpp"
#include "guide.hpp"
#include "guide_pics.hpp"
#include "hitbox_colours.hpp"
#include "keylabel.hpp"
#include "music.hpp"
#include "mod_remove.hpp"
#include "pak_build.hpp"
#include "keep_pak.hpp"
#include "pictures.hpp"
#include "sorter.hpp"
#include "suite_update.hpp"
#include "this_pc.hpp"
#include "ui.hpp"
#include "uninstall.hpp"
#include "update_push.hpp"
#include "version.hpp"
#include "../../updater/src/update_install.hpp"   // sf6up::Progress

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")

namespace {

template <class T> void release(T*& p) { if (p) { p->Release(); p = nullptr; } }

// ---------------------------------------------------------------------------------------------
// Colours (sampled from the game's Battle Settings page at 1080p)
// ---------------------------------------------------------------------------------------------

D2D1_COLOR_F rgb(uint32_t c, float a = 1.f) {
    return D2D1::ColorF(((c >> 16) & 0xFF) / 255.f, ((c >> 8) & 0xFF) / 255.f, (c & 0xFF) / 255.f, a);
}

const uint32_t kBgA = 0x080B17, kBgB = 0x121931, kLine = 0xB3B3B3, kText = 0xE4E4E4, kTextSoft = 0xC9CCD4, kTextDim = 0x7D8088,
               kDark = 0x34363B, kBlue = 0x5BB0F0, kBlueDeep = 0x1756B8, kBar = 0x1565D8, kYellow = 0xFDBF3F, kRed = 0xFF7B7B,
               kRedDeep = 0xB23232, kRowA = 0x23242A, kRowB = 0x1A1B20, kRowEdge = 0x5A5B63;

// ---------------------------------------------------------------------------------------------
// The model
// ---------------------------------------------------------------------------------------------

struct Item {
    int id = 0;
    std::wstring path;
    bool reading = true;
    Classification c;
    bool nsfw = false, replace = false;
    enum Done { None, Installing, Installed, Skipped, Failed } done = None;
    std::wstring placed_to;
    Msg error;
    float progress = -1.f;
    bool exists = false;
    std::wstring series;               // a music track: the series folder it goes into ("": the default series, Wael3rd)
};

enum Action { A_NONE, A_ROW, A_LEFT, A_RIGHT, A_TOGGLE, A_BROWSE, A_GAME, A_INSTALL, A_REMOVE, A_QUIT, A_MIN, A_CLOSE,
              A_TAB, A_CAT, A_OPEN, A_LAUNCH, A_CELL, A_MAX, A_NSFW, A_UPDATE, A_ZIP,   // A_TAB / A_CAT / A_CELL: item is the tab / the category / the cell
              A_MLEFT, A_MRIGHT,                // a track's series (Installed, Music): item is its row
              A_NEW_SERIES, A_RENAME, A_IMAGE, A_ADD_TRACKS, A_DEL_SERIES, A_EDIT_OK, A_EDIT_CANCEL,
              A_CROP_SAVE, A_CROP_CENTRE, A_CROP_OTHER, A_CROP_CANCEL, A_CRASH, A_CRASH_SHOW, A_SEND,
              A_HOME_MAIN, A_HOME_CHOOSE, A_HOME_BACK, A_HOME_INSTALL,   // the Home: its big button, the list of mods, its install
              A_HOME_ROW, A_HOME_LEFT, A_HOME_RIGHT,                     // a row of that list: item is the row
              A_STARTUP,                                                 // the Home's "Start with Windows" box
              A_MORE, A_HBACK, A_HOME_NEWS, A_HOME_PLAY, A_MORE_ROW,
              A_HELP_XLINK, A_HELP_LINK, A_HELP_PREV, A_HELP_NEXT, A_HELP_ZOOM, A_HELP_ZCLOSE, A_HELP_PAD, A_HELP_ACT,   // the Help section (see help_*)
              A_DEL, A_UNDO, A_ADD_LINK,
              A_LOST_REINSTALL, A_LOST_REMOVE,   // the red line of a mod whose files are gone: Reinstall, Remove (item: its index in App::reinstall)
              A_CTX_ROW, A_CTX_OUT,
              A_ITEM_GO,                         // Add mods: a mod's own button (Install, Replace; item: its row)
              A_TOUR_NEXT, A_TOUR_SKIP,          // the tutorial's card
              A_SHOW, A_SHOW_KEY, A_HIDDEN_ONLY, A_FLUFFY_ONLY,   // Installed, Costumes: an outfit's row (item: its card, row: its row), H, V
              A_DLG_BTN, A_DLG_CHECK,
              A_UN_NEXT,
              A_HB_GAUGE, A_HB_RESET, A_HB_RESET_ALL };   // More > Hitbox Colours: a gauge's track pressed (item: its row; the mouse then
                                                          // drags its value), the key hints R and Del   // More > Uninstall: the panel's button after the run (Next, Done, Close)   // the dialog the Manager draws itself: a button (item), its On / Off row   // the context menu: a row (item), a click anywhere else   // the gear, the header's Back, "What's new", "Play anyway", a row of the More page (item)

struct Hit {
    D2D1_RECT_F r;
    Action a;
    int item = -1;
    bool sub = false;
    int row = -1;                      // A_SHOW: the outfit's row in its card
};

// The Installed page: what the game folder already holds, one InstCat per mod folder
struct InstEntry {
    std::wstring name;
    uint64_t stamp = 0;                // its size and date: a mod replaced by another has its picture read again
    std::vector<int> outs;             // a costume: its outfits in costume_slots.ini (indexes in App::show), in the file's order
    bool later = false;                // a costume without outfit there that the loader has not built since it came: its switch comes
                                       // after the game's next start (else, e.g. an add-on, it never gets one: nothing is said)
    std::wstring path;                 // a mod of Fluffy's: where it is ("": under its category's folder, entry_path)
};
struct InstGroup {
    enum Kind { Character, Several, AllChars, Common, Flat } kind = Flat;
    std::wstring name;                 // Character: the folder's name
    std::wstring folder;               // the folder its entries are in, under the category's ("": the category's own)
    std::vector<InstEntry> entries;
};
struct InstCat {
    TextId label = T__COUNT;
    std::wstring dir;                  // under reframework
    bool present = false;              // the folder is there
    bool pictures = false;             // shown as a grid of the mods' pictures (colour files have none: a list of names)
    bool colours = false;              // color_mods: a list of rows (one per colour mod), grouped by character
    bool music = false;                // music_mods: its series and their tracks (App::music)
    bool fluffy = false;               // the costume mods Fluffy Mod Manager installed: shown or hidden here, never moved nor deleted
    int count = 0;
    std::vector<InstGroup> groups;
};

const UINT MSG_INIT = WM_APP + 1, MSG_CLASSIFIED = WM_APP + 2, MSG_PROGRESS = WM_APP + 3, MSG_PLACED = WM_APP + 4,
           MSG_PICTURE = WM_APP + 5, MSG_UPDATE = WM_APP + 6, MSG_CRASH = WM_APP + 7, MSG_SENT = WM_APP + 8,
           MSG_GAME_GONE = WM_APP + 9,   // the game's process ended (the Home's install waits for it)
           MSG_TRAY = WM_APP + 10,       // the icon near the clock: a click, its menu, a click on its notification
           MSG_PUSH = WM_APP + 11,       // update_push.hpp: wParam 0 a version the server says is the latest, 1 a line for the log
           MSG_UNINSTALL = WM_APP + 12,  // More > Uninstall's run ended (lParam: an UninstallResult)
           MSG_UNINSTALL_PROGRESS = WM_APP + 13;   // where that run is: wParam items done, lParam of the total

struct InitResult { int gen; bool costume_ok, stage_ok; std::string costume_note, stage_note; };
struct ClassResult { int gen; int item; Classification c; };
struct PlacedResult { int item; PlaceResult r; };
struct PicResult { std::wstring key; bool ok = false; ModPicture pic; };
// kind: 0 a look-up (check, self), 1 the suite installed (inst), 2 the sorter itself (sinst)
struct UpdateResult {
    int gen = 0; int kind = 0; std::string tag; SuiteCheck check; SelfCheck self; SuiteInstall inst; SelfInstall sinst;
    bool ref_ask = false;     // the Home's install stopped before anything: the player's dinput8.dll differs from the release's (ref_cmp)
    RefCompare ref_cmp;
};

// A mod's picture as the window holds it. Its key: the size asked, the mod's stamp, its path.
struct Pic {
    enum State { Loading, None, Ready } state = Loading;
    int w = 0, h = 0;
    std::vector<uint8_t> px;           // until its bitmap is made
    ID2D1Bitmap* bmp = nullptr;
    ID2D1RenderTarget* owner = nullptr;   // the target the bitmap was made for
};

// ---------------------------------------------------------------------------------------------
// The worker: classification and copies, one at a time
// ---------------------------------------------------------------------------------------------

struct Job {
    enum Type { Init, Classify, Place } type = Classify;
    int gen = 0, item = 0, seq = 0;
    std::wstring path, game_dir;
    Classification c;
    bool nsfw = false, replace = false;
};

class Worker {
public:
    HWND target = nullptr;
    std::wstring work_dir;
    std::atomic<bool> quit{false};

    void start() { th_ = std::thread([this] { loop(); }); }
    void push(Job j) { { std::lock_guard<std::mutex> l(m_); q_.push_back(std::move(j)); } cv_.notify_one(); }
    void stop() {
        quit = true;
        cv_.notify_one();
        if (th_.joinable()) th_.join();
    }
    bool busy() { std::lock_guard<std::mutex> l(m_); return busy_ || !q_.empty(); }

private:
    std::thread th_;
    std::mutex m_;
    std::condition_variable cv_;
    std::deque<Job> q_;
    bool busy_ = false;
    ClassifyContext ctx_;

    struct Prog { HWND h; int item; int last; std::atomic<bool>* quit; };
    static void on_progress(void* p, uint64_t done, uint64_t total) {
        Prog* pr = static_cast<Prog*>(p);
        const int pm = total ? int(done * 1000 / total) : 0;
        if (pm != pr->last) { pr->last = pm; PostMessageW(pr->h, MSG_PROGRESS, (WPARAM)pr->item, (LPARAM)pm); }
    }

    void loop() {
        for (;;) {
            Job j;
            {
                std::unique_lock<std::mutex> l(m_);
                cv_.wait(l, [&] { return quit || !q_.empty(); });
                if (quit) return;
                j = std::move(q_.front());
                q_.pop_front();
                busy_ = true;
            }
            if (j.type == Job::Init) {
                ctx_.game_dir = j.game_dir;
                ctx_.work_dir = work_dir;
                classify_init(ctx_);
                auto* r = new InitResult{j.gen, ctx_.costume_ok, ctx_.stage_ok, ctx_.costume_note, ctx_.stage_note};
                if (!PostMessageW(target, MSG_INIT, 0, (LPARAM)r)) delete r;
            } else if (j.type == Job::Classify) {
                auto* r = new ClassResult{j.gen, j.item, {}};
                const double t0 = step_clock();
                double t1 = t0;
                {
                    std::lock_guard<std::mutex> lock(archive_mutex());   // not while the picture thread reads an archive
                    t1 = step_clock();
                    r->c = classify(j.path, ctx_, j.seq);
                }
                char t[120];
                snprintf(t, sizeof t, "classify: %.0f ms (%.0f ms waiting for the picture thread), %s: ", (step_clock() - t1) * 1000.0,
                         (t1 - t0) * 1000.0, category_key(r->c.cat));
                step_log(t + to_utf8(j.path));
                if (!PostMessageW(target, MSG_CLASSIFIED, 0, (LPARAM)r)) delete r;
            } else {
                Prog pr{target, j.item, -1, &quit};
                auto* r = new PlacedResult{j.item, place_item(j.game_dir, j.c, j.nsfw, j.replace, on_progress, &pr)};
                if (!PostMessageW(target, MSG_PLACED, 0, (LPARAM)r)) delete r;
            }
            std::lock_guard<std::mutex> l(m_);
            busy_ = false;
        }
    }
};

// ---------------------------------------------------------------------------------------------
// The picture thread: the mods' pictures, in the order they were asked for
// ---------------------------------------------------------------------------------------------

class PicThread {
public:
    HWND target = nullptr;
    std::wstring work_dir, cache_dir;

    void start() { th_ = std::thread([this] { loop(); }); }
    // when: the time of the drawing that asks. What the last drawing asked for is read first (the cells in sight now, not the
    // ones scrolled past), in the order it asked.
    void want(const std::wstring& key, const std::wstring& path, int side, double when) {
        { std::lock_guard<std::mutex> l(m_); q_.push_back({key, path, side, when}); }
        cv_.notify_one();
    }
    void stop() {
        { std::lock_guard<std::mutex> l(m_); quit_ = true; }
        cv_.notify_one();
        if (th_.joinable()) th_.join();
    }

private:
    struct Job { std::wstring key, path; int side = 0; double when = 0; };
    std::thread th_;
    std::mutex m_;
    std::condition_variable cv_;
    std::deque<Job> q_;
    bool quit_ = false;

    void loop() {
        const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
        {
            PictureLoader loader(work_dir, cache_dir);
            for (;;) {
                Job j;
                {
                    std::unique_lock<std::mutex> l(m_);
                    cv_.wait(l, [&] { return quit_ || !q_.empty(); });
                    if (quit_) break;
                    auto pick = q_.begin();
                    for (auto it = q_.begin(); it != q_.end(); ++it) if (it->when > pick->when) pick = it;
                    j = std::move(*pick);
                    q_.erase(pick);
                }
                auto* r = new PicResult;
                r->key = j.key;
                r->ok = loader.load(j.path, j.side, r->pic);
                if (!PostMessageW(target, MSG_PICTURE, 0, (LPARAM)r)) delete r;
            }
        }
        if (com) CoUninitialize();
    }
};

// ---------------------------------------------------------------------------------------------
// The update thread: SF6 OVERDRIVE EDITION's latest release, looked up and installed off the window's thread
// ---------------------------------------------------------------------------------------------

enum { OPT_LANG = 0, OPT_SELF = 1, OPT_SUITE = 2, OPT_STARTUP = 3, OPT_KEEPPAK = 4, OPT_KEEPEXIST = 5, OPT_REMOVE = 6,
       OPT_SUPPORT = 7 };   // the Options page's rows, top to bottom; OPT_SUPPORT.. = the support links shown (opt_rows())
// More > Uninstall's rows, top to bottom: four tick rows (UN_TICKS: the suite, the Manager, the mods, everything), Steam's check,
// the action row
enum { UN_SUITE = 0, UN_MANAGER = 1, UN_MODS = 2, UN_ALL = 3, UN_STEAM = 4, UN_GO = 5, UN_ROWS = 6, UN_TICKS = 4 };

// The "Support the project" links: brand names (never translated) and addresses, ONE table. An entry with an empty address is not shown:
// adding a link later = filling its address in here.
struct SupportLink { const wchar_t* name; const wchar_t* url; };
constexpr SupportLink kSupportLinks[] = {
    { L"Patreon", L"https://www.patreon.com/Wael3rd" },   // first = the one put forward (monthly), as on the guide site
    { L"Ko-fi",   L"https://ko-fi.com/wael3rd" },
};
// The n-th link that is shown (empty address skipped), or null
const SupportLink* support_link(int n) {
    for (const SupportLink& l : kSupportLinks)
        if (l.url[0] && n-- == 0) return &l;
    return nullptr;
}
int opt_rows() {
    int n = OPT_SUPPORT;
    while (support_link(n - OPT_SUPPORT)) ++n;
    return n;
}
// The pages: 0 To install (Add mods), 1 Installed, 2 Options, 3 Crash report, 4 Home, 5 More (the gear's page: Crash report, Options,
// Hitbox Colours, Check for updates, Uninstall). The top bar shows Home, Add mods, Installed and Help; the others open from the
// gear. Q / E go along 4, 0, 1, 6, 3, 2.
constexpr int kPages = 10;   // 6: Help (the player's guide: a tab of the header, F1 from any page), 7: Support me, 8: Uninstall (More),
                             // 9: Hitbox Colours (More)
constexpr int kStepPages = 7;
const int kTabOrder[kStepPages] = { 4, 0, 1, 6, 7, 3, 2 };   // 7: Support me (the tab after Help)
enum { MORE_CRASH = 0, MORE_OPTIONS = 1, MORE_HITBOX = 2, MORE_CHECK = 3, MORE_TOUR = 4, MORE_UNINSTALL = 5, MORE_ROWS = 6 };   // the More page's rows
// More > Hitbox Colours (page 9, hitbox_colours.hpp): the list at the left has one row per box kind, in kHbOrder (indexes in
// bc::kKinds: the hitbox and the hurtboxes first); the panel at the right has the selected kind's rows: three gauges for its
// colour, one for its fill opacity, one for its outline's thickness, Reset
enum { HB_HUE = 0, HB_SAT = 1, HB_VAL = 2, HB_ALPHA = 3, HB_LINE = 4, HB_RESET = 5, HB_ROWS = 6 };
constexpr int kHbOrder[bc::kCount] = { 1, 2, 9, 10, 11, 3, 5, 6, 7, 4, 0, 8 };
// a kind's name, by its index in bc::kKinds
constexpr TextId kHbNames[bc::kCount] = { T_HB_K_CLASH, T_HB_K_HITBOX, T_HB_K_HURTBOX, T_HB_K_HURT_INVULN, T_HB_K_PROXIMITY, T_HB_K_PUSHBOX,
                                          T_HB_K_THROWBOX, T_HB_K_THROWHURT, T_HB_K_UNIQUE, T_HB_K_HURT_STARTUP, T_HB_K_HURT_RECOVERY,
                                          T_HB_K_HURT_HITSTUN };
enum { CR_DUMP = 0, CR_MAKE = 1, CR_SEND = 2, CR_ROWS = 3 };   // the Crash report page's rows

struct UpdateJob {
    int kind = 0;                      // as UpdateResult's
    int gen = 0;
    std::wstring game_dir, manifest;
    bool asked = false;                // a look-up: the player pressed the key
    SuiteCheck check;                  // an install: what the look-up offered
    SelfCheck self;                    // the sorter's own: the same
    sf6up::Progress* progress = nullptr;   // an install: where it is, read by the window
    std::wstring assets;               // tests: the zips read from that folder (the Manager's own, the suite's)
    std::string lang;
    std::string tag;                   // a look-up: the release the server announced (its own manifest), "" the latest
    bool running = false;              // an install: the game was running when it was asked
    bool home = false;                 // the suite's install: the Home's (chosen), else the update the look-up offers
    std::vector<std::string> chosen;   // the Home's choice, its needs added (suite_choice_closure)
    int ref = 0;                       // the Home's install, a dinput8.dll there: 0 compared first (the player asked when it differs),
                                       // 1 the player said Replace, 2 Keep
};

// Detached: a look-up still on the network when the window closes is left behind, never waited for (what it works on is
// shared with the window and outlives it). An install keeps the window open instead (WM_CLOSE).
class UpdateThread {
public:
    void start(HWND target) {
        s_->target = target;
        std::thread([s = s_] { loop(*s); }).detach();
    }
    void push(UpdateJob j) {
        { std::lock_guard<std::mutex> l(s_->m); s_->q.push_back(std::move(j)); }
        s_->cv.notify_one();
    }
    void stop() {
        { std::lock_guard<std::mutex> l(s_->m); s_->quit = true; }
        s_->cv.notify_one();
    }

private:
    struct Shared {
        std::mutex m;
        std::condition_variable cv;
        std::deque<UpdateJob> q;
        bool quit = false;
        HWND target = nullptr;
    };
    std::shared_ptr<Shared> s_ = std::make_shared<Shared>();

    static void loop(Shared& s) {
        for (;;) {
            UpdateJob j;
            {
                std::unique_lock<std::mutex> l(s.m);
                s.cv.wait(l, [&] { return s.quit || !s.q.empty(); });
                if (s.quit) return;
                j = std::move(s.q.front());
                s.q.pop_front();
            }
            auto* r = new UpdateResult;
            r->gen = j.gen;
            r->kind = j.kind;
            r->tag = j.tag;
            bool asked = false;
            if (j.kind == 1 && j.home && j.ref == 0 && std::find(j.chosen.begin(), j.chosen.end(), std::string(kBaseId)) != j.chosen.end()) {
                // a REFramework already there: the release's compared with it first; another build stops here (the player's word)
                r->ref_cmp = suite_reframework_compare(j.game_dir, j.check, j.assets, j.progress);
                if (r->ref_cmp.state == RefCompare::Failed) suite_log(j.game_dir, "REFramework not compared, the player's kept: " + r->ref_cmp.why);
                asked = r->ref_ask = r->ref_cmp.state == RefCompare::Differs;
            }
            if (asked) {}
            else if (j.kind == 1) r->inst = suite_install(j.game_dir, j.check, j.lang, j.running, j.progress, j.home ? &j.chosen : nullptr, j.assets, j.ref == 1);
            else if (j.kind == 2) r->sinst = self_install(j.self, j.lang, j.progress, L"", j.assets);
            else r->check = suite_check(j.game_dir, j.asked, j.manifest, &r->self, j.tag);
            std::lock_guard<std::mutex> l(s.m);
            if (s.quit || !PostMessageW(s.target, MSG_UPDATE, 0, (LPARAM)r)) delete r;
            if (s.quit) return;
        }
    }
};

// ---------------------------------------------------------------------------------------------
// Drawing resources
// ---------------------------------------------------------------------------------------------

struct Fonts {
    IDWriteTextFormat *row = nullptr, *cat = nullptr, *sub = nullptr, *band = nullptr, *label = nullptr, *value = nullptr,
                      *value_wrap = nullptr, *footer = nullptr, *key = nullptr, *caption = nullptr, *drop_sub = nullptr,
                      *drop_kinds = nullptr, *button = nullptr, *strip = nullptr, *title = nullptr, *drop_title = nullptr,
                      *big = nullptr, *line = nullptr, *sub_wrap = nullptr, *dlg = nullptr, *title_wrap = nullptr,
                      *hero = nullptr, *h1 = nullptr, *num = nullptr, *ctitle = nullptr;   // the Help's big title, a chapter's / page's title, a chapter's number   // the Home: its big button, its centred lines
};

ID2D1Factory* g_d2d = nullptr;
IDWriteFactory* g_dw = nullptr;
Fonts g_f;

IDWriteTextFormat* make_format(float size, DWRITE_FONT_WEIGHT w, DWRITE_FONT_STRETCH st, bool wrap = false,
                               DWRITE_TEXT_ALIGNMENT al = DWRITE_TEXT_ALIGNMENT_LEADING) {
    IDWriteTextFormat* f = nullptr;
    // Bahnschrift has Latin, Greek and Cyrillic; for the rest DirectWrite's fallback picks a font for the locale given here
    // (which Han shapes: Japanese, Simplified or Traditional Chinese)
    g_dw->CreateTextFormat(L"Bahnschrift", nullptr, w, DWRITE_FONT_STYLE_NORMAL, st, size, language_locale(), &f);
    if (!f) return nullptr;
    f->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_EMERGENCY_BREAK : DWRITE_WORD_WRAPPING_NO_WRAP);
    f->SetParagraphAlignment(wrap ? DWRITE_PARAGRAPH_ALIGNMENT_NEAR : DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    f->SetTextAlignment(al);
    return f;
}

// The formats carry the language's locale (the font DirectWrite falls back to): made again when the language changes
bool make_fonts() {
    for (IDWriteTextFormat** f : {&g_f.row, &g_f.cat, &g_f.sub, &g_f.band, &g_f.label, &g_f.value, &g_f.value_wrap, &g_f.footer, &g_f.key,
                                  &g_f.caption, &g_f.drop_sub, &g_f.drop_kinds, &g_f.button, &g_f.strip, &g_f.title, &g_f.drop_title,
                                  &g_f.big, &g_f.line, &g_f.sub_wrap, &g_f.dlg, &g_f.title_wrap, &g_f.hero, &g_f.h1, &g_f.num, &g_f.ctitle})
        release(*f);
    const auto SC = DWRITE_FONT_STRETCH_SEMI_CONDENSED, C = DWRITE_FONT_STRETCH_CONDENSED;
    g_f.row = make_format(19.5f, DWRITE_FONT_WEIGHT_NORMAL, SC);
    g_f.cat = make_format(16.f, DWRITE_FONT_WEIGHT_NORMAL, SC);
    g_f.sub = make_format(15.5f, DWRITE_FONT_WEIGHT_NORMAL, SC);
    g_f.dlg = make_format(19.5f, DWRITE_FONT_WEIGHT_NORMAL, SC, true);   // a dialog's question, wrapped
    g_f.sub_wrap = make_format(15.5f, DWRITE_FONT_WEIGHT_NORMAL, SC, true);   // a mod's name on two lines
    g_f.band = make_format(17.f, DWRITE_FONT_WEIGHT_NORMAL, SC);
    g_f.label = make_format(16.5f, DWRITE_FONT_WEIGHT_NORMAL, SC);
    g_f.value = make_format(16.f, DWRITE_FONT_WEIGHT_NORMAL, SC);
    g_f.value_wrap = make_format(16.f, DWRITE_FONT_WEIGHT_NORMAL, SC, true);
    g_f.footer = make_format(17.f, DWRITE_FONT_WEIGHT_NORMAL, SC);
    g_f.key = make_format(12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, C, false, DWRITE_TEXT_ALIGNMENT_CENTER);
    g_f.caption = make_format(12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, SC);
    g_f.drop_sub = make_format(17.5f, DWRITE_FONT_WEIGHT_NORMAL, SC, false, DWRITE_TEXT_ALIGNMENT_CENTER);
    g_f.drop_kinds = make_format(15.f, DWRITE_FONT_WEIGHT_NORMAL, SC, false, DWRITE_TEXT_ALIGNMENT_CENTER);
    g_f.button = make_format(19.5f, DWRITE_FONT_WEIGHT_NORMAL, SC, false, DWRITE_TEXT_ALIGNMENT_CENTER);
    g_f.strip = make_format(16.f, DWRITE_FONT_WEIGHT_NORMAL, SC);
    g_f.title = make_format(23.f, DWRITE_FONT_WEIGHT_BOLD, SC);
    g_f.title_wrap = make_format(23.f, DWRITE_FONT_WEIGHT_BOLD, SC, true);   // a Help page's title, wrapped
    g_f.drop_title = make_format(34.f, DWRITE_FONT_WEIGHT_BOLD, SC);
    g_f.big = make_format(23.f, DWRITE_FONT_WEIGHT_SEMI_BOLD, SC, false, DWRITE_TEXT_ALIGNMENT_CENTER);
    g_f.line = make_format(19.f, DWRITE_FONT_WEIGHT_NORMAL, SC, false, DWRITE_TEXT_ALIGNMENT_CENTER);
    g_f.hero = make_format(50.f, DWRITE_FONT_WEIGHT_BOLD, C, true);
    g_f.h1 = make_format(34.f, DWRITE_FONT_WEIGHT_BOLD, SC, true);
    g_f.num = make_format(46.f, DWRITE_FONT_WEIGHT_BOLD, C);
    g_f.ctitle = make_format(19.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, SC, true);   // a card's title
    return g_f.row != nullptr;
}

bool init_graphics() {
    if (g_d2d) return true;
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &g_d2d))) return false;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&g_dw)))) return false;
    return make_fonts();
}

// ---------------------------------------------------------------------------------------------
// The application
// ---------------------------------------------------------------------------------------------

struct App {
    UiOptions opt;
    std::wstring game_dir;
    int gen = 0;                      // game folder generation: results of an older one are ignored
    bool loading = false, costume_ok = false, stage_ok = false;
    std::string costume_note, stage_note;
    std::vector<Item> items;
    int next_id = 1, seq = 0;
    int sel = 0;                      // selected item (index)
    float list_scroll = 0, panel_scroll = 0, list_h = 0, list_view = 0, panel_h = 0, panel_view = 0;
    D2D1_RECT_F list_rect{}, panel_rect{};
    std::vector<Hit> hits;
    POINT mouse{-1, -1};
    double sel_t0 = 0;                // when the selection changed (the marquee waits a little)
    bool installing = false, install_done_note = false;
    int install_total = 0, install_count = 0;
    double install_t0 = 0;             // step_clock() at Install (timing.log)
    HWND hwnd = nullptr;
    Worker* worker = nullptr;
    ID2D1HwndRenderTarget* rt = nullptr;
    ID2D1DCRenderTarget* dcrt = nullptr;   // use_dc: the window drawn into its DC (its own target reported it hidden while shown)
    bool use_dc = false;
    int occluded_paints = 0;
    ClassifyContext shot_ctx;         // --shot: classification in line
    float W = 1180, H = 720;          // DIPs
    bool tracking = false;
    bool animating = false;           // the last frame drew something that moves (a marquee, the reading dots)
    int page = 0;                     // 0: To install, 1: Installed
    int cat = 0;                      // Installed: the selected category
    std::vector<InstCat> inst;
    bool inst_grid = false;           // Installed: the cursor is in the grid of pictures (else on the categories)
    int inst_sel = 0;                 // the selected cell there (in the order they are drawn)
    std::map<std::wstring, Pic> pics; // the mods' pictures asked for so far
    PicThread* pic_thread = nullptr;
    PictureLoader* shot_loader = nullptr;   // --shot: the pictures read in line
    bool game_running = false;        // StreetFighter6.exe is there (looked at every two seconds)
    double game_checked = -100;       // when it was last looked at
    double launch_t0 = -100;          // when Steam was last asked to start the game
    bool launch_failed = false;
    Msg inst_note;                    // Installed: what the last N did (a move, or why not), shown until the next key or click
    bool inst_note_error = false;
    std::vector<std::wstring> inst_multi;   // Installed: the mods chosen with Ctrl / Shift click (their full paths)
    WPARAM click_keys = 0;                   // the click being handled: its MK_CONTROL / MK_SHIFT (the keys as the mouse saw them)
    float click_x = 0;                       // and where it is, in DIPs (a gauge pressed: its value)
    std::vector<HeldMod> undo_items;        // Installed: the mods removed a moment ago (mod_remove.hpp); Undo puts them back
    std::vector<std::wstring> undo_names;   // their names as the bar says them
    struct CtxRow { int id = 0; std::wstring label; int icon = 0; bool danger = false, sep = false; D2D1_RECT_F r{}; };
    struct Ctx {                            // Installed: the menu the Manager draws itself (right click, Menu key, Shift+F10)
        bool open = false;
        int cell = -1, sel = -1;            // the card it is for, the row lit
        float x = 0, y = 0, w = 0, h = 0;   // where it is (DIP)
        double t0 = 0;                      // when it opened (a fade of 100 ms)
        std::vector<CtxRow> rows;
    } ctx;
    struct Dlg {                            // the one dialog the Manager draws itself (dlg_open): never an OS box
        bool open = false;
        int kind = 0, n = 0;                // what a Yes does (DLG_*), a count the question named
        std::wstring q, more;               // the question, the muted line under it
        std::vector<std::wstring> btn;      // the buttons, in reading order (Yes before No)
        int focus = 0;                      // a button, or -1: the On / Off row
        double t0 = 0;                      // when it opened (a fade of 120 ms)
        std::function<void(App&, int)> on;  // a dialog with its own buttons (dlg_ask): what a press does, given the button's index
        // an On / Off row under the muted line (dlg_check), the Options rows' look: its label, its muted line, its state (read by
        // on()), the button that had the keys before it (Down goes back there)
        bool has_check = false, check = false;
        std::wstring check_label, check_more;
        int last_btn = 0;
    } dlg;
    int tour = -1;                    // the tutorial (the first start, More > its row): its step, -1 not shown
    D2D1_RECT_F tour_r{};             // what the step shows, noted while its page is drawn
    UpdateThread* updater = nullptr;
    int opt_sel = 0;                  // Options: the selected row (OPT_LANG .. OPT_SUPPORT + n)
    // Options: its rows scroll when they do not fit (a small window, long texts): the scroll, the page's height and view, and
    // where each row was drawn (from the page's top, the last paint) to bring the selected one into view
    float opt_scroll = 0, opt_h = 0, opt_view = 0;
    std::vector<std::pair<float, float>> opt_row_y;
    int up_busy = 0;                  // 1: the latest release is being looked up, 2: an update is being installed
    bool up_self = false;             // up_busy 2: the sorter's own update (else the suite's)
    bool self_restart = false;        // the sorter replaced itself: the new exe is started, this window closes
    sf6up::Progress up_progress;      // up_busy 2: where the install is (written by the update thread)
    SuiteCheck up_check;              // what the last look-up found
    SelfCheck self_check;             // the same for the sorter itself
    Msg up_note;                      // the update was installed: said until the next update action
    bool kept_zip = false;            // a zip kept by the updates (has_kept_zip), looked at on the Options page and after an update
    std::string up_fail;              // it was not: the updater's own sentence, in the language of the moment (up_fail_text: drawn again after a language change)
    int up_fail_kind = 0;             // its updater Fail kind and `what`, the sentence being made at each draw
    std::string up_fail_what;
    // Music
    std::vector<MusicSeries> music;   // Installed, Music: the series of music_mods (the default one first)
    std::vector<std::wstring> series_list;   // the folder series, the values of a track's Series (To install)
    int edit = 0;                     // a series name being typed in the footer: 1 a new series, 2 a series renamed (edit_from)
    std::wstring edit_text, edit_from;
    double edit_t0 = 0;               // the caret blinks from there
    struct Crop {                     // the crop tool of a series' logo (a screen over the Installed tab)
        bool on = false;
        std::wstring series;          // its folder
        std::wstring src;             // the picture cropped
        DecodedImage img;             // for the screen (its longer side 2048 at most)
        ID2D1Bitmap* bmp = nullptr;
        ID2D1RenderTarget* owner = nullptr;
        double cx = 0, cy = 0, side = 0;   // the square kept, in the picture's own pixels
        bool drag = false;
        float mx0 = 0, my0 = 0;
        double cx0 = 0, cy0 = 0;
        D2D1_RECT_F box{};            // where the picture is drawn
        float k = 1.f;                // DIPs per pixel of the picture
    } crop;
    // The crash report (Options)
    bool crash_dump = true;           // the crash dump goes in the report (the .bat's default answer, Yes)
    int crash_sel = CR_MAKE;          // the Crash report page's row under the cursor
    bool crash_signed = false;        // a sign-in for the mods' server is on this PC (Report a bug's, or the tests')
    bool send_busy = false;           // the report is on its way to the server
    bool sent_tried = false;          // a send of the last report was tried: send_last says how it went
    CrashSent send_last;
    bool crash_busy = false;
    CrashLook crash;                  // what the game folder holds, looked at on the Options page
    CrashReport crash_last;           // the last report made
    Msg crash_note;
    bool crash_note_error = false;
    // The Home (page 4): the suite installed and updated in one press
    bool home_list = false;           // its list of mods is open ("Choose mods")
    int home_sel = 0;                 // the list's row (home_rows: REFramework, the release's packages, then its INSTALL row)
    float home_scroll = 0, home_view = 0, home_h = 0;
    std::map<std::string, bool> home_on;   // the list's choice, per package id (a package not there: on when nothing of the
                                           // suite is installed, else on when it is installed)
    bool home_wait = false;           // its install was asked while the game runs: it starts once the game's process ends
    HANDLE game_proc = nullptr, game_wait = nullptr;   // that process, its wait (RegisterWaitForSingleObject)
    bool up_home = false;             // up_busy 2: the Home's install (it ends on the Home's own "installed" state)
    bool home_done = false;           // the last install from the Home ended well: its big button starts the game
    std::string home_version;         // that install's release
    std::vector<std::string> home_left;   // what it could not install (package names)
    bool home_wait_choice = false;    // home_wait: the install waiting is the list's choice (else the update offered)
    bool home_news = false;           // the Home's "What's new" screen (an update's lines) is open
    int back_page = 5;                // where Back / Esc go from a page that is not the Home or More (5, or 4 after a drop)
    int more_sel = 0;                 // the More page's row under the cursor
    // The Help section (the player's guide, guide.hpp): level 0 the chapters, 1 the pages of a chapter, 2 a page
    guide::Doc help;                  // the guide in the language of the moment (help_code)
    std::string help_code;
    bool help_ps = false;             // the controller buttons with PlayStation names (settings.ini help_pad=ps)
    int help_level = 0, help_ch = 0, help_page = 0;
    float help_scroll = 0, help_h = 0, help_view = 0;
    bool help_reveal = false;         // the focused card / link is brought into view at the next paint
    int help_focus = -1;              // the target (in help_t) the keys are on, -1 none
    std::string help_want;            // the target the focus goes to when the next paint registers it: its address ("#page-id"), or "*" = the first card
    int help_zoom = -1;               // a picture of the page shown full size (its index), -1 none
    struct HelpTarget { D2D1_RECT_F r; std::string url; };   // url: "#id" (a page / chapter), "https://...", "@back", "@pad", "@zoom:N"
    std::vector<HelpTarget> help_t;   // what the keys move between, in reading order, as drawn at the last paint (cards, links in texts, buttons)
    std::vector<HelpTarget> help_x;   // what only the mouse reaches (the breadcrumb's links)
    struct HelpPic { int w = 0, h = 0, bw = 0, bh = 0, state = 0; std::vector<uint8_t> px; ID2D1Bitmap* bmp = nullptr; ID2D1RenderTarget* owner = nullptr; bool ok = false; };   // w, h: the pack's; bw, bh: the decoded bitmap's
    std::map<std::string, HelpPic> help_pics;
    bool check_asked = false;         // "Check for updates" was pressed: its answer is said when the look-up ends
    Msg more_msg;                     // that answer
    bool more_err = false;
    // Files dropped on the Home: sorted and placed at once when nothing needs a question; what became of them
    bool drop_pending = false;
    std::vector<std::pair<bool, std::wstring>> drop_lines;   // true: added (checked), false: why not
    // The server push (update_push.hpp): the version it announced, being confirmed against that release's own manifest
    std::string push_tag;
    int push_tries = 0;
    UpdatePush push;
    // This PC (this_pc.hpp): the icon near the clock, Start with Windows, the installed copy
    bool tray = false;                // the icon is there: the window's X hides the window to it
    int balloon = 0;                  // what its last notification was about: 1 the suite's update, 2 the Manager's
    bool startup_on = false;          // Start with Windows (its shortcut in the Startup folder)
    bool keep_pak = true;             // Options: record the archives the Manager installs for the loader to hollow (keep_pak.hpp)
    std::vector<NeedsReinstall> reinstall;   // Installed: the mods the Slots Loader had to leave out (overdrive_needs_reinstall.json)
    // The ones with "gone" (their bytes are found nowhere: kept in the game's pak only) have a red line on the Home and the Installed page
    // with Reinstall / Remove; the ones dealt with are kept here (the loader rewrites its file at its next build) and left out of the list
    std::vector<std::string> lost_done;      // archive_lc of the mods reinstalled or removed since the Manager started
    int lost_focus = -1;                     // the keys' focus on those buttons: 2 * line + (0 Reinstall, 1 Remove), -1 none
    std::string lost_pend;                   // Reinstall: the archive (archive_lc) whose chosen file differs from the installed one, the dialog asks
    std::wstring lost_pend_file;             //   ... and that file
    Msg lost_note;                           // the Home's line after Reinstall / Remove (the Installed page uses its footer note)
    bool lost_note_error = false;
    // Installed, the costume categories: each outfit shown or hidden in the game (costume_show.hpp, costume_slots.ini)
    bool show_file = false;           // costume_slots.ini was read (else: no file yet, the game not started with that loader)
    unsigned long show_err = 0;       // there but not readable (its Windows error): said in the footer, no outfit rows
    std::vector<ShowEntry> show;      // its outfits, in the file's order
    bool fluffy_only = false;        // FluffyReplaceOnly=yes (costume_mods\settings.ini): every outfit of Fluffy's mods is hidden
    bool hidden_only = false;        // V: only the mods with a hidden outfit (the costume categories)
    int out_cell = -1, out_row = 0;   // the outfit row the cursor is on, in the card out_cell (another card: its first row)
    bool home_on_pc = false;          // the Home's install copied the Manager to this PC (the line that says so)
    Msg pc_note;                      // Options: what the last Start with Windows / Remove did
    bool pc_note_error = false;
    // More > Uninstall (uninstall.hpp): what the game folder holds, the page's tick rows, the questions' answers, the run off the
    // window's thread and its progress, then its panels (what it did, Steam's check, the Manager's own removal)
    UninstallScan un_scan;
    int un_sel = 0;                   // the row under the cursor (UN_SUITE ... UN_GO)
    bool un_tick[UN_TICKS] = {};      // the tick rows
    bool un_verify = false;           // Steam's check of the game files at the end (with the suite)
    bool un_remove_ref = false;       // the REFramework question's answer
    bool un_busy = false;
    int un_stage = 0;                 // 0 the rows, 1 the run (its progress), 2 what it did, 3 Steam's check asked, 4 the Manager's removal
    int un_done = 0, un_total = 0;    // the run's items done, of its total (MSG_UNINSTALL_PROGRESS)
    UninstallResult un_result;
    bool un_ran = false;              // a run was made (not the Manager alone)
    bool un_manager = false;          // the Manager's own removal follows (its row was ticked)
    std::string un_mgr_fail;          // its removal failed: why (the panel says it, its button goes to the Home)
    std::vector<Msg> un_note;         // the footer: why it cannot start now
    bool un_note_error = false;
    // More > Hitbox Colours (hitbox_colours.hpp): the Training Lab's box colours as its settings file gives them (read when the
    // page opens, written at each change), the cursor (a list row, or a row of the panel), the gauge the mouse drags
    HbFile hb;
    int hb_sel = 0;                   // the list's row under the cursor (an index in kHbOrder)
    bool hb_panel = false;            // the keys are in the panel
    int hb_row = 0;                   // the panel's row under the cursor (HB_HUE ... HB_RESET)
    int hb_hsv[bc::kCount][3] = {};   // each kind's hue / saturation / brightness as the gauges show them (a grey keeps its hue)
    int hb_drag = -1;                 // the gauge the mouse holds (HB_HUE ... HB_LINE), -1: none
    bool hb_drag_dirty = false;       // it changed the value: written when the mouse lets go
    D2D1_RECT_F hb_track[HB_RESET]{}; // the gauges' tracks, where they were drawn last
    float hb_scroll = 0, hb_h = 0, hb_view = 0;   // the list, when the window is too low for its rows
    Msg hb_note;                      // the footer: why the last change was not written (red)

    Item* find(int id) { for (auto& it : items) if (it.id == id) return &it; return nullptr; }
};

App g_app;

double now_s() {
    static LARGE_INTEGER f{};
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return double(c.QuadPart) / double(f.QuadPart);
}

std::wstring W8(const std::string& s) { return from_utf8(s); }
bool rtl_letter(wchar_t c) { return (c >= 0x0590 && c <= 0x08FF) || (c >= 0xFB1D && c <= 0xFDFF) || (c >= 0xFE70 && c <= 0xFEFF); }

// A letter of a script without capitals (Hebrew, Arabic, kana, Han, Hangul): the game's titles keep one size there
bool uncased_letter(wchar_t c) {
    return rtl_letter(c) || (c >= 0x1100 && c <= 0x11FF) || (c >= 0x2E80 && c <= 0xD7FF) || (c >= 0xF900 && c <= 0xFAFF) ||
           (c >= 0xFF66 && c <= 0xFFDC);
}

// The paragraph direction of a text: the one of its first letter (a mod's Latin name stays left to right in Arabic)
bool rtl_text(const std::wstring& s) {
    for (wchar_t c : s) {
        if (c == 0x200F || rtl_letter(c)) return true;
        if (c == 0x200E || IsCharAlphaW(c)) return false;
    }
    return false;
}

// One of the tool's own sentences: in Arabic it reads right to left even when it starts with "Slots Loader" or a file name
// (a right-to-left mark in front: no width, and the first "letter" rtl_text() and DirectWrite meet)
std::wstring marked(std::wstring s) {
    for (wchar_t c : s) if (rtl_letter(c)) { s.insert(s.begin(), L'\u200F'); break; }
    return s;
}

std::wstring T(TextId id) { return marked(from_utf8(tr(id))); }
// The name of a file type in an Open box's drop-down: the language's word and the list of extensions (Windows lays the box out)
std::wstring filter_name(TextId id, const char* extensions) { return from_utf8(tr(id, {extensions})); }
// What is put into a right-to-left sentence (a file name in quotes, a path, a count) keeps its own direction and stays in
// one piece: an embedding of its own direction around each argument
std::vector<std::string> isolated(const std::vector<std::string>& a) {
    if (!language_rtl()) return a;
    std::vector<std::string> o;
    // U+202B / U+202A (right-to-left / left-to-right embedding) ... U+202C (pop)
    for (const std::string& s : a) o.push_back((rtl_text(from_utf8(s)) ? "\xE2\x80\xAB" : "\xE2\x80\xAA") + s + "\xE2\x80\xAC");
    return o;
}

std::wstring T(TextId id, const std::vector<std::string>& a) { return marked(from_utf8(tr(id, isolated(resolve_args(a))))); }
std::wstring T(const Msg& m) { return m.id == T__COUNT ? std::wstring() : marked(from_utf8(tr(m.id, isolated(resolve_args(m.args))))); }

std::wstring upper(const std::wstring& s) {
    std::wstring u = s;
    if (!u.empty()) LCMapStringEx(language_locale(), LCMAP_UPPERCASE, s.c_str(), (int)s.size(), &u[0], (int)u.size(), nullptr, nullptr, 0);
    return u;
}

// A mod its button can install now (one already in the game folder: the button says Replace)
bool item_can_go(const Item& it) {
    return !it.reading && it.c.cat != Category::Unknown && it.done != Item::Installed && it.done != Item::Installing;
}

// The line under a mod only says something: nothing to choose there (its button is on its row)
bool item_has_sub(const Item& it) {
    if (it.reading) return false;
    if (it.c.cat == Category::Unknown) return true;
    return it.exists || it.done != Item::None;
}

// A music track goes into music_mods, or into the folder of the series chosen for it
void apply_series(Item& it) {
    if (it.c.music == Classification::Track) it.c.dest_dir = std::wstring(kMusicDir) + (it.series.empty() ? L"" : L"\\" + it.series);
}

void refresh_exists(App& a) {
    a.series_list = music_series_folders(a.game_dir);
    for (auto& it : a.items)
        it.exists = !it.reading && it.c.cat != Category::Unknown && it.done != Item::Installed &&
                    destination_exists(a.game_dir, it.c, it.nsfw);
}

void invalidate(App& a) { if (a.hwnd) InvalidateRect(a.hwnd, nullptr, FALSE); }

// The updater's sentence of a failed install, in the language of the moment (the Options page's Language row changes it at once)
std::string up_fail_text(const App& a) {
    std::string s = suite_fail_text(a.up_fail_kind, a.up_fail_what, language());
    for (char& c : s) if (c == '\n') c = ' ';
    return s.empty() ? a.up_fail : s;
}

// ---- actions ----

void queue_classify(App& a, Item& it) {
    it.reading = true;
    it.done = Item::None;
    if (a.worker) {
        Job j;
        j.type = Job::Classify;
        j.gen = a.gen;
        j.item = it.id;
        j.path = it.path;
        j.seq = ++a.seq;
        a.worker->push(j);
    }
}

// series: music tracks added for that series (the Installed tab's Add tracks); "" the default one
void add_paths(App& a, const std::vector<std::wstring>& paths, const std::wstring& series = L"") {
    for (auto& p : paths) {
        bool dup = false;
        for (auto& it : a.items) {
            if (lower_w(it.path) != lower_w(p)) continue;
            dup = true;
            if (!series.empty() && it.done != Item::Installed) { it.series = series; apply_series(it); }   // asked again for a series
        }
        if (dup) continue;
        Item it;
        it.id = a.next_id++;
        it.path = p;
        it.series = series;
        it.c.path = p;
        std::wstring q = p;
        while (!q.empty() && (q.back() == L'\\' || q.back() == L'/')) q.pop_back();
        it.c.name = q.substr(q.find_last_of(L"\\/") + 1);
        a.items.push_back(it);
        queue_classify(a, a.items.back());
    }
    a.install_done_note = false;
    invalidate(a);
}

void scan_installed(App& a);
void show_load(App& a);
void queue_update_check(App& a, bool asked, bool keep_notes = false, const std::string& tag = "");
void set_startup(App& a, bool on);
void remove_from_pc(App& a);
void keep_existing(App& a);
void notify_updates(App& a);

void finalize_removals(App& a);
void un_enter(App& a);
void hb_enter(App& a);
void hb_flush(App& a);
void reload_reinstall(App& a);
void ctx_close(App& a);

void set_game_dir(App& a, const std::wstring& dir) {
    finalize_removals(a);   // the mods removed in the folder left go to the Recycle Bin
    if (a.page == 9) hb_flush(a);   // Hitbox Colours: a change not written yet belongs to the folder left
    a.game_dir = dir;
    reload_reinstall(a);
    a.inst_multi.clear();   // the mods chosen were the other folder's
    if (a.hwnd && !dir.empty()) mods_recycle_leftovers(a.hwnd, dir);   // what a crash left in the holding folder (mod_remove.hpp)
    if (a.page == 1) scan_installed(a);
    if (a.page == 8 && a.un_stage == 0) un_enter(a);   // More > Uninstall: what the other folder holds
    if (a.page == 9) hb_enter(a);                      // More > Hitbox Colours: the other folder's settings
    ++a.gen;
    a.loading = !dir.empty();
    a.costume_ok = a.stage_ok = false;
    if (a.worker) {
        Job j;
        j.type = Job::Init;
        j.gen = a.gen;
        j.game_dir = dir;
        a.worker->push(j);
        for (auto& it : a.items) if (it.done != Item::Installed) queue_classify(a, it);
    }
    a.up_check = SuiteCheck();        // another folder: what is installed there is looked at again (an older answer is ignored)
    a.up_busy = 0;
    queue_update_check(a, false);
    invalidate(a);
}

void select(App& a, int i) {
    if (a.items.empty()) return;
    i = std::max(0, std::min(i, (int)a.items.size() - 1));
    if (i != a.sel) { a.sel_t0 = now_s(); a.panel_scroll = 0; }
    a.sel = i;
}

void change_value(App& a, int i, int dir) {
    if (i < 0 || i >= (int)a.items.size()) return;
    Item& it = a.items[i];
    if (!it.reading && it.c.music == Classification::Track && it.done != Item::Installed && it.done != Item::Installing) {
        // its series: the default one, then the series of music_mods, round
        std::vector<std::wstring> all(1);
        all.insert(all.end(), a.series_list.begin(), a.series_list.end());
        int k = 0;
        for (int j = 0; j < (int)all.size(); ++j) if (_wcsicmp(all[j].c_str(), it.series.c_str()) == 0) k = j;
        const int n = (int)all.size();
        it.series = all[((k + (dir < 0 ? -1 : 1)) % n + n) % n];
        apply_series(it);
        if (it.done == Item::Skipped || it.done == Item::Failed) it.done = Item::None;
        refresh_exists(a);
    } else if (!it.reading && it.c.cat == Category::Costume && it.done != Item::Installed && it.done != Item::Installing) {
        it.nsfw = !it.nsfw;
        if (it.done == Item::Skipped || it.done == Item::Failed) it.done = Item::None;
        refresh_exists(a);
    }
    invalidate(a);
}

bool install_ready(const App& a) { return !a.game_dir.empty() && a.up_busy != 2 && !a.un_busy; }   // not while the suite itself is being replaced

// One more mod handed to the worker; pressed while others are being placed, it joins them
void place_push(App& a, Item& it) {
    if (!a.installing) {
        a.install_total = a.install_count = 0;
        a.install_t0 = step_clock();
        a.installing = true;
        a.install_done_note = false;
    }
    it.done = Item::Installing;
    it.progress = 0;
    ++a.install_total;
    if (a.worker) {
        Job j;
        j.type = Job::Place;
        j.item = it.id;
        j.c = it.c;
        j.game_dir = a.game_dir;
        j.nsfw = it.nsfw;
        j.replace = it.exists && it.replace;
        a.worker->push(j);
    }
}

// A mod's own button: Install, or Replace when the game folder has it already
void install_item(App& a, int i) {
    if (!install_ready(a) || i < 0 || i >= (int)a.items.size() || !item_can_go(a.items[i])) return;
    a.items[i].replace = a.items[i].exists;
    place_push(a, a.items[i]);
    step_log("install: 1 item to place");
    invalidate(a);
}

// The mods Install all takes: those not in the game folder yet (one already there keeps its Replace button)
int install_all_count(const App& a) {
    int n = 0;
    for (auto& it : a.items) n += item_can_go(it) && !it.exists;
    return n;
}

void install_all(App& a) {
    if (a.installing || !install_ready(a)) return;
    int n = 0;
    for (auto& it : a.items) {
        if (!item_can_go(it)) continue;
        if (it.exists && !it.replace) { it.done = Item::Skipped; continue; }
        place_push(a, it);
        ++n;
    }
    if (n == 0) a.install_done_note = true;
    else step_log("install: " + std::to_string(n) + " item(s) to place");
    invalidate(a);
}

void set_page(App& a, int page);

// ---- files dropped on the Home: sorted and placed at once when nothing needs a question, the result said on the Home ----

// Every dropped item is read: placed when nothing asks the player (an outfit that may be NSFW, a mod already there), else the
// To install page asks
void drop_finish(App& a) {
    a.drop_pending = false;
    a.drop_lines.clear();
    std::vector<std::wstring> good;
    for (auto& it : a.items) {
        const std::string name = to_utf8(it.c.name);
        if (it.done == Item::Installed) good.push_back(W8(name));
        else if (it.done == Item::Skipped) a.drop_lines.push_back({false, T(T_DROP_SKIPPED, {name})});
        else if (it.done == Item::Failed) a.drop_lines.push_back({false, T(T_DROP_FAIL, {name, tr(it.error)})});
        else a.drop_lines.push_back({false, T(T_DROP_FAIL, {name, tr(T_CAT_UNKNOWN)})});
    }
    if (good.size() > 3) a.drop_lines.insert(a.drop_lines.begin(), {true, T(T_DROP_ADDED_N, {std::to_string(good.size())})});
    else for (size_t k = good.size(); k-- > 0;) a.drop_lines.insert(a.drop_lines.begin(), {true, T(T_DROP_ADDED, {to_utf8(good[k])})});
    if (a.drop_lines.size() > 4) a.drop_lines.resize(4);
    a.items.clear();
    a.sel = 0;
    a.list_scroll = 0;
    a.install_done_note = false;
    invalidate(a);
}

// After a classification (and nothing else running): place, or ask
void drop_progress(App& a) {
    if (!a.drop_pending || a.installing) return;
    for (auto& it : a.items) if (it.reading) return;
    for (auto& it : a.items) {
        if (it.c.cat == Category::Unknown || it.done == Item::Installed) continue;
        if (it.c.nsfw_guess || it.exists) {   // the question is the To install page's: NSFW yes / no, Replace
            a.drop_pending = false;
            set_page(a, 0);
            a.back_page = 4;
            return;
        }
    }
    install_all(a);
    if (!a.installing) drop_finish(a);
}

void drop_files(App& a, const std::vector<std::wstring>& paths) {
    if (a.tour >= 0) { a.tour = -1; save_settings_value("tour", "done"); set_page(a, 0); }   // a mod dropped while the tutorial is shown: understood
    if (a.page == 4 && !a.home_list && a.items.empty() && !a.drop_pending) {
        a.drop_lines.clear();
        a.home_news = false;
        if (a.game_dir.empty()) { a.drop_lines.push_back({false, T(T_HOME_GAME_MISSING)}); invalidate(a); return; }
        if (a.up_busy == 2 || a.installing || a.home_wait) { a.drop_lines.push_back({false, T(T_DROP_WAIT)}); invalidate(a); return; }
        a.drop_pending = true;
        add_paths(a, paths);
        return;
    }
    add_paths(a, paths);   // the list is there already, or another page: the To install page, which asks
    set_page(a, 0);
    a.back_page = 4;
}

void remove_selected(App& a) {
    if (a.items.empty() || a.sel >= (int)a.items.size()) return;
    if (a.items[a.sel].done == Item::Installing) return;
    a.items.erase(a.items.begin() + a.sel);
    if (a.sel >= (int)a.items.size()) a.sel = std::max(0, (int)a.items.size() - 1);
    a.sel_t0 = now_s();
    invalidate(a);
}

void browse(App& a) {
    if (!a.hwnd) return;
    IFileOpenDialog* d = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return;
    DWORD o = 0;
    d->GetOptions(&o);
    d->SetOptions(o | FOS_ALLOWMULTISELECT | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST);
    d->SetTitle(T(D_ADD).c_str());
    const std::wstring f_mods = filter_name(D_FILTER_MODS, "*.zip; *.7z; *.rar; *.pak; *.user.2; *.mp3; *.ogg; *.wav; *.flac");
    const std::wstring f_music = filter_name(D_FILTER_MUSIC, "*.mp3; *.ogg; *.wav; *.flac");
    COMDLG_FILTERSPEC spec[] = { { f_mods.c_str(), L"*.zip;*.7z;*.rar;*.pak;*.user.2;*.mp3;*.ogg;*.wav;*.flac" },
                                 { f_music.c_str(), L"*.mp3;*.ogg;*.wav;*.flac" }, { L"*.*", L"*.*" } };
    d->SetFileTypes(3, spec);
    std::vector<std::wstring> paths;
    if (SUCCEEDED(d->Show(a.hwnd))) {
        IShellItemArray* arr = nullptr;
        if (SUCCEEDED(d->GetResults(&arr)) && arr) {
            DWORD n = 0;
            arr->GetCount(&n);
            for (DWORD i = 0; i < n; ++i) {
                IShellItem* si = nullptr;
                if (FAILED(arr->GetItemAt(i, &si))) continue;
                PWSTR p = nullptr;
                if (SUCCEEDED(si->GetDisplayName(SIGDN_FILESYSPATH, &p)) && p) { paths.push_back(p); CoTaskMemFree(p); }
                si->Release();
            }
            arr->Release();
        }
    }
    d->Release();
    if (!paths.empty()) add_paths(a, paths);
}

// ---- the dialog the Manager draws itself (Painter::dialog): a question, a muted line, Yes / No (or OK) ----

enum { DLG_NOT_GAME = 0, DLG_KEEP = 1, DLG_REMOVE = 2, DLG_LOST_DIFF = 3, DLG_ASK = 4 };

void dlg_open(App& a, int kind, int n = 0) {
    App::Dlg& d = a.dlg;
    d = App::Dlg();
    d.open = true;
    d.kind = kind;
    d.n = n;
    if (kind == DLG_NOT_GAME) { d.q = T(D_NOT_GAME); d.btn = {T(T_OK)}; d.focus = 0; }
    else if (kind == DLG_LOST_DIFF) {
        std::string nm;
        for (auto& r : a.reinstall) if (r.archive_lc == a.lost_pend) nm = keep_pak_lost_name(r);
        d.q = T(T_LOST_DIFF_Q);
        d.more = T(T_LOST_DIFF_MORE, {nm});
        d.btn = {T(T_YES), T(T_NO)};
        d.focus = 1;   // No by default
    } else {
        d.q = kind == DLG_KEEP ? (n == 1 ? T(T_KEEPEXIST_CONFIRM_ONE) : T(T_KEEPEXIST_CONFIRM, {std::to_string(n)})) : T(T_REMOVE_CONFIRM);
        d.more = T(kind == DLG_KEEP ? (n == 1 ? T_KEEPEXIST_CONFIRM_MORE_ONE : T_KEEPEXIST_CONFIRM_MORE) : T_REMOVE_CONFIRM_MORE);
        d.btn = {T(T_YES), T(T_NO)};
        d.focus = 1;   // No by default
    }
    d.t0 = now_s();
    a.ctx.open = false;
    invalidate(a);
}

// A dialog with its own buttons (reading order) and focus: on(a, button) once one is pressed; it may open the next dialog. Esc and
// the window's close answer nothing (the dialog closes)
void dlg_ask(App& a, const std::wstring& q, const std::wstring& more, std::vector<std::wstring> btn, int focus, std::function<void(App&, int)> on) {
    App::Dlg& d = a.dlg;
    d = App::Dlg();
    d.open = true;
    d.kind = DLG_ASK;
    d.q = q;
    d.more = more;
    d.btn = std::move(btn);
    d.focus = focus;
    d.on = std::move(on);
    d.t0 = now_s();
    a.ctx.open = false;
    invalidate(a);
}

// The open dialog gets an On / Off row under its muted line (label, a muted line under it, the state it starts with): the mouse
// and Left / Right / Enter / Space switch it, Up / Down go between it and the buttons; on() reads a.dlg.check
void dlg_check(App& a, const std::wstring& label, const std::wstring& more, bool on) {
    App::Dlg& d = a.dlg;
    d.has_check = true;
    d.check = on;
    d.check_label = label;
    d.check_more = more;
    d.last_btn = std::max(0, d.focus);
    invalidate(a);
}

// The keys go to a button or (-1) to the On / Off row; the button left is remembered (Down from the row goes back to it)
void dlg_focus(App& a, int f) {
    if (a.dlg.focus >= 0) a.dlg.last_btn = a.dlg.focus;
    a.dlg.focus = f;
    invalidate(a);
}

void pick_game(App& a) {
    if (!a.hwnd || a.up_busy == 2 || a.un_busy) return;
    IFileOpenDialog* d = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return;
    DWORD o = 0;
    d->GetOptions(&o);
    d->SetOptions(o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    d->SetTitle(T(D_PICK_GAME).c_str());
    if (!a.game_dir.empty()) {
        IShellItem* f = nullptr;
        if (SUCCEEDED(SHCreateItemFromParsingName(a.game_dir.c_str(), nullptr, IID_PPV_ARGS(&f))) && f) { d->SetFolder(f); f->Release(); }
    }
    std::wstring chosen;
    if (SUCCEEDED(d->Show(a.hwnd))) {
        IShellItem* si = nullptr;
        if (SUCCEEDED(d->GetResult(&si)) && si) {
            PWSTR p = nullptr;
            if (SUCCEEDED(si->GetDisplayName(SIGDN_FILESYSPATH, &p)) && p) { chosen = p; CoTaskMemFree(p); }
            si->Release();
        }
    }
    d->Release();
    if (chosen.empty()) return;
    if (!is_game_dir(chosen)) {
        dlg_open(a, DLG_NOT_GAME);   // nothing follows its OK: the folder is not taken
        return;
    }
    save_settings_game_dir(chosen);
    set_game_dir(a, chosen);
}

// ---- the Installed page ----

int compare_names(const std::wstring& x, const std::wstring& y) {
    return CompareStringEx(LOCALE_NAME_INVARIANT, NORM_IGNORECASE | SORT_DIGITSASNUMBERS, x.c_str(), (int)x.size(), y.c_str(),
                           (int)y.size(), nullptr, nullptr, 0) - CSTR_EQUAL;
}

// What a mod folder holds: its folders and its mod files, sorted. The loaders' own files (README, settings, caches, the
// folders whose name starts with a dot) are not mods.
void list_mods(const std::wstring& dir, bool colours, std::vector<InstEntry>& folders, std::vector<InstEntry>& files) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(long_path_w(dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        const std::wstring n = fd.cFileName;
        if (n.empty() || n[0] == L'.') continue;
        const uint64_t stamp = ((uint64_t(fd.ftLastWriteTime.dwHighDateTime) << 32) | fd.ftLastWriteTime.dwLowDateTime) ^
                               ((uint64_t(fd.nFileSizeLow) << 32) | fd.nFileSizeHigh);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { folders.push_back({n, stamp}); continue; }
        const std::wstring l = lower_w(n);
        auto ends = [&](const wchar_t* e) { const size_t k = wcslen(e); return l.size() > k && l.compare(l.size() - k, k, e) == 0; };
        if (ends(L".zip") || ends(L".7z") || ends(L".rar") || ends(L".pak") || (colours && ends(L".user.2"))) files.push_back({n, stamp});
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    auto less = [](const InstEntry& x, const InstEntry& y) { return compare_names(x.name, y.name) < 0; };
    std::sort(folders.begin(), folders.end(), less);
    std::sort(files.begin(), files.end(), less);
}

// ---- the mods whose files are gone from this PC (overdrive_needs_reinstall.json, "gone"): a red line, Reinstall, Remove ----
// The loader's list, less what was dealt with since the Manager started (it rewrites its file at its next build)
void reload_reinstall(App& a) {
    a.reinstall = keep_pak_needs_reinstall(a.game_dir);
    for (size_t i = a.reinstall.size(); i-- > 0;)
        if (std::find(a.lost_done.begin(), a.lost_done.end(), a.reinstall[i].archive_lc) != a.lost_done.end()) a.reinstall.erase(a.reinstall.begin() + i);
}
// The lines of the red block: the indexes (in App::reinstall) of the "gone" ones
std::vector<int> lost_idx(const App& a) {
    std::vector<int> v;
    for (int i = 0; i < (int)a.reinstall.size(); ++i) if (a.reinstall[i].gone) v.push_back(i);
    return v;
}
const float kLostRowH = 46.f;
// The Installed page: the room the red lines take between the panel's title band and its grid
float lost_block_h(const App& a) { const size_t n = lost_idx(a).size(); return n ? n * kLostRowH + 4.f : 0.f; }

void scan_installed(App& a) {
    static const struct { TextId label; const wchar_t* dir; bool by_char, colours; } kCats[] = {
        { T_I_COSTUMES, L"costume_mods", true, false }, { T_I_COSTUMES_NSFW, L"costume_mods_nsfw", true, false },
        { T_I_STAGES, L"stage_mods", false, false },    { T_I_UI, L"ui_mods", false, false },
        { T_I_TITLE, L"title_mods", false, false },     { T_CAT_COLOURS, L"color_mods", true, true },
        { T_CAT_MUSIC, L"music_mods", false, false },    { T_I_SOUNDS, L"sound_mods", true, false },
        { T_I_VFX, L"vfx_mods", true, false },
    };
    a.inst.clear();
    // the choice stays across a new look at the folder (the window coming back to the front looks again): what is gone leaves it
    a.inst_multi.erase(std::remove_if(a.inst_multi.begin(), a.inst_multi.end(),
        [](const std::wstring& p) { return GetFileAttributesW(long_path_w(p).c_str()) == INVALID_FILE_ATTRIBUTES; }), a.inst_multi.end());
    a.music = music_scan(a.game_dir);
    a.series_list.clear();
    for (auto& s : a.music) if (!s.folder.empty()) a.series_list.push_back(s.folder);
    for (auto& k : kCats) {
        InstCat c;
        c.label = k.label;
        c.dir = k.dir;
        c.music = lower_w(k.dir) == L"music_mods";
        c.pictures = !k.colours && !c.music;
        c.colours = k.colours;
        const std::wstring dir = a.game_dir + L"\\reframework\\" + k.dir;
        const DWORD at = a.game_dir.empty() ? INVALID_FILE_ATTRIBUTES : GetFileAttributesW(long_path_w(dir).c_str());
        c.present = at != INVALID_FILE_ATTRIBUTES && (at & FILE_ATTRIBUTE_DIRECTORY);
        if (c.music) {   // its series (the default one is there even before music_mods is)
            for (auto& s : a.music) c.count += (int)s.tracks.size();
            a.inst.push_back(c);
            continue;
        }
        if (c.present) {
            const auto by_name = [](const InstEntry& x, const InstEntry& y) { return compare_names(x.name, y.name) < 0; };
            std::vector<InstEntry> folders, files;
            list_mods(dir, k.colours, folders, files);
            if (k.by_char) {
                // one folder per character; a mod at the root is for several characters
                InstGroup all, several;
                all.kind = InstGroup::AllChars;
                several.kind = InstGroup::Several;
                several.entries = files;
                for (auto& fe : folders) {
                    const std::wstring& f = fe.name;
                    InstGroup g;
                    g.kind = InstGroup::Character;
                    g.name = g.folder = f;
                    std::vector<InstEntry> in_folders, in_files;
                    list_mods(dir + L"\\" + f, k.colours, in_folders, in_files);
                    g.entries = in_folders;
                    g.entries.insert(g.entries.end(), in_files.begin(), in_files.end());
                    std::sort(g.entries.begin(), g.entries.end(), by_name);
                    if (g.entries.empty()) continue;
                    if (lower_w(f) == L"all_chars") { all.entries = g.entries; all.folder = f; continue; }
                    if (lower_w(f) == L"common" && lower_w(k.dir) == L"vfx_mods") g.kind = InstGroup::Common;   // common effects (no fighter)
                    c.groups.push_back(g);
                }
                if (!all.entries.empty()) c.groups.insert(c.groups.begin(), all);
                if (!several.entries.empty()) c.groups.insert(c.groups.begin(), several);
            } else {
                InstGroup g;
                g.entries = folders;
                g.entries.insert(g.entries.end(), files.begin(), files.end());
                std::sort(g.entries.begin(), g.entries.end(), by_name);
                if (!g.entries.empty()) c.groups.push_back(g);
            }
            for (auto& g : c.groups) c.count += (int)g.entries.size();
        }
        a.inst.push_back(c);
    }
    reload_reinstall(a);
    show_load(a);   // (it adds Fluffy's category, the last one)
    a.cat = std::max(0, std::min(a.cat, (int)a.inst.size() - 1));
}

std::wstring entry_path(const App& a, const InstCat& c, const InstGroup& g, const InstEntry& e) {
    if (!e.path.empty()) return e.path;
    return a.game_dir + L"\\reframework\\" + c.dir + L"\\" + (g.folder.empty() ? std::wstring() : g.folder + L"\\") + e.name;
}

// The Slots Loader left this mod out (its files are gone from this PC, overdrive_needs_reinstall.json): reinstall it
bool needs_reinstall(const App& a, const InstCat& c, const InstGroup& g, const InstEntry& e) {
    if (a.reinstall.empty()) return false;
    std::string rel = to_utf8(lower_w(c.dir + L"\\" + (g.folder.empty() ? std::wstring() : g.folder + L"\\") + e.name));
    for (auto& ch : rel) if (ch == '\\') ch = '/';
    for (auto& n : a.reinstall) if (n.archive_lc == rel) return true;
    return false;
}

// ---- Installed, the costume categories: each outfit shown or hidden in the game (costume_show.hpp, costume_slots.ini) ----
// Under each mod's picture, a row per outfit it gives in the game (its section of costume_slots.ini): the outfit's name, Shown /
// Hidden; a click on the row, H on it, or the menu's row switches it (only its show= line is written). A mod the file does not
// list yet, come after the loader's last build, says it gets its switch after the game's next start; one the loader has already
// built without an outfit of its own (an add-on, colour-only or parts: it never gets a section) says nothing. V: only the mods
// with a hidden outfit.

bool show_category(const InstCat& c) { return c.fluffy || (c.pictures && (c.dir == L"costume_mods" || c.dir == L"costume_mods_nsfw")); }
bool fluffy_page(const App& a) {
    return a.page == 1 && !a.game_dir.empty() && a.cat >= 0 && a.cat < (int)a.inst.size() && a.inst[a.cat].fluffy;
}
// Shown in the game: its own show=, and not one of Fluffy's while they only replace
bool out_shown(const App& a, int i) { return a.show[i].shown && !(a.fluffy_only && show_from_fluffy(a.show[i], nullptr)); }
bool show_page(const App& a) {
    return a.page == 1 && !a.game_dir.empty() && a.cat >= 0 && a.cat < (int)a.inst.size() && show_category(a.inst[a.cat]);
}
bool hidden_filter(const App& a, const InstCat& c) { return a.hidden_only && a.show_file && show_category(c); }
// The outfit rows under the cards: in the costume categories, unless costume_slots.ini is there but cannot be read
bool show_strips(const App& a, const InstCat& c) { return show_category(c) && !a.game_dir.empty() && !a.show_err; }
int hidden_count(const App& a, const InstEntry& e) {
    int n = 0;
    for (int i : e.outs) n += out_shown(a, i) ? 0 : 1;
    return n;
}
const float kOutH = 30.f, kOutGap = 4.f, kStripTop = 6.f;
float strip_h(const InstEntry& e) {   // its rows under the card (the promise's line when it has none yet; nothing for an add-on)
    const int rows = (int)e.outs.size();
    if (!rows) return e.later ? kStripTop + kOutH + 4.f : 0.f;
    return kStripTop + rows * kOutH + (rows - 1) * kOutGap + 4.f;
}

// A file's or folder's newest time (written or created: a copy keeps its download's write time, its creation is the install's), 0 none
uint64_t newest_time(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d)) return 0;
    auto u = [](const FILETIME& f) { return (uint64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime; };
    return std::max(u(d.ftCreationTime), u(d.ftLastWriteTime));
}

// costume_slots.ini read again, each of its outfits given to its mod's card (show_match). Called with every look at the folders.
// A card without outfit there gets the "after the game's next start" line only when the loader has not built since the mod came
// (its registry.json / outfits.json, written by every build, a mod added or removed making one, are older than the mod): built
// since without a section, it is no outfit of its own (an add-on, colour-only or parts) and never gets one.
// Fluffy's mods come last, as a category of their own made from the file alone (they are not in costume_mods): there when it names one,
// or while "Replace only" is on.
void show_load_fluffy(App& a);
void show_load(App& a) {
    a.show.clear();
    a.inst.erase(std::remove_if(a.inst.begin(), a.inst.end(), [](const InstCat& c) { return c.fluffy; }), a.inst.end());
    a.show_file = false;
    a.show_err = 0;
    for (auto& c : a.inst) for (auto& g : c.groups) for (auto& e : g.entries) { e.outs.clear(); e.later = false; }
    if (a.game_dir.empty()) return;
    std::string text;
    const ShowFile rf = show_read_file(a.game_dir + L"\\" + kCostumeSlotsIniRel, text, &a.show_err);
    if (rf == ShowFile::Failed) return;
    a.show_file = rf == ShowFile::Read;
    if (a.show_file) a.show = show_parse(text);
    std::vector<ShowCard> cards;
    std::vector<InstEntry*> at;
    for (auto& c : a.inst) {
        if (!show_category(c)) continue;
        for (auto& g : c.groups) for (auto& e : g.entries) { cards.push_back({c.dir, g.folder, e.name}); at.push_back(&e); }
    }
    const std::vector<int> m = show_match(a.show, cards);
    for (size_t i = 0; i < m.size(); ++i) if (m[i] >= 0 && !show_from_fluffy(a.show[i], nullptr)) at[m[i]]->outs.push_back((int)i);
    const std::wstring data = a.game_dir + L"\\reframework\\data\\SF6_Costumes_Data\\";
    const uint64_t built = std::max(newest_time(data + L"registry.json"), newest_time(data + L"outfits.json"));
    for (auto& c : a.inst) {
        if (!show_category(c)) continue;
        for (auto& g : c.groups)
            for (auto& e : g.entries)
                if (e.outs.empty()) e.later = !a.show_file || !built || newest_time(entry_path(a, c, g, e)) > built;
    }
    show_load_fluffy(a);
}

// A path the loader wrote: UTF-8, else this PC's code page
std::wstring path_text(const std::string& s) {
    for (const UINT cp : {(UINT)CP_UTF8, (UINT)CP_ACP}) {
        const int n = MultiByteToWideChar(cp, cp == CP_UTF8 ? MB_ERR_INVALID_CHARS : 0, s.data(), (int)s.size(), nullptr, 0);
        if (n <= 0) continue;
        std::wstring w(n, L'\0');
        MultiByteToWideChar(cp, 0, s.data(), (int)s.size(), &w[0], n);
        return w;
    }
    return std::wstring();
}

void show_load_fluffy(App& a) {
    std::string text;
    a.fluffy_only = show_read_file(a.game_dir + L"\\" + kCostumeSettingsRel, text) == ShowFile::Read && show_replace_only(text);
    InstCat c;
    c.label = T_I_FLUFFY;
    c.fluffy = c.pictures = c.present = true;
    std::wstring mods;   // Fluffy's folder of mods (the loader keeps where it found Fluffy): their pictures, Show in Explorer
    if (show_read_file(a.game_dir + L"\\reframework\\data\\SF6_Costumes_Data\\fluffy_location.txt", text) == ShowFile::Read) {
        while (!text.empty() && (unsigned char)text.back() <= ' ') text.pop_back();
        if (!text.empty()) mods = path_text(text) + L"\\Games\\SF6\\Mods\\";
    }
    for (size_t i = 0; i < a.show.size(); ++i) {
        std::string name;
        if (!show_from_fluffy(a.show[i], &name)) continue;
        const std::wstring fighter = from_utf8(a.show[i].fighter), n = from_utf8(name);
        auto g = std::find_if(c.groups.begin(), c.groups.end(), [&](const InstGroup& x) { return x.name == fighter; });
        if (g == c.groups.end()) {
            InstGroup ng;
            ng.kind = InstGroup::Character;
            ng.name = fighter;
            g = c.groups.insert(c.groups.end(), ng);
        }
        auto e = std::find_if(g->entries.begin(), g->entries.end(), [&](const InstEntry& x) { return x.name == n; });
        if (e == g->entries.end()) {
            InstEntry ne;
            ne.name = n;
            const bool in_game = n == L"natives" || lower_w(n).rfind(L"re_chunk_000.pak.patch_", 0) == 0;
            ne.path = in_game || mods.empty() ? a.game_dir + L"\\" + n : mods + n;
            ne.stamp = newest_time(ne.path);
            e = g->entries.insert(g->entries.end(), ne);
            ++c.count;
        }
        e->outs.push_back((int)i);
    }
    if (c.count || a.fluffy_only) a.inst.push_back(c);
}

// The Installed page's panel: where it is in the window, and the grid of pictures of the selected category (a section per
// group, its heading first; y from the top of what scrolls). The same for the drawing and for the cursor's moves.
const float kFluffyRowH = 52.f;   // Fluffy's category: its "Replace only" row above the grid
struct InstPanel { float px, pr, top, y0, bottom, lx, gx1; };
InstPanel inst_panel(const App& a) {
    InstPanel p;
    p.px = 36.f + std::floor((a.W - 72.f) * 0.33f) + 48.f;
    p.pr = a.W - 36.f;
    p.top = 108.f;
    p.y0 = p.top + 40.f + lost_block_h(a) + (fluffy_page(a) ? kFluffyRowH : 0.f);   // the red lines of the mods whose files are gone come first
    p.bottom = a.H - 100.f;
    p.lx = p.px + 22.f;
    p.gx1 = p.pr - 16.f;
    return p;
}
struct GridCell { D2D1_RECT_F r; int group = 0, entry = 0; };
struct GridHead { float y = 0; int group = 0, count = 0; };   // count: its cards shown (V: the hidden ones only)
struct Grid {
    std::vector<GridCell> cells;
    std::vector<GridHead> heads;
    float height = 0, pic_h = 0;
};
const float kHeadH = 34.f, kNameH = 46.f, kColourH = 36.f;

// ---- the Installed page's Music: a row per series (its disc, its name, how many tracks), its tracks under it ----
bool is_music(const App& a) { return a.page == 1 && a.cat >= 0 && a.cat < (int)a.inst.size() && a.inst[a.cat].music && !a.game_dir.empty(); }
struct MRow { int s = 0, t = -1; float y = 0, h = 0; };   // t -1: the series' own row
const float kSeriesH = 62.f, kTrackH = 34.f, kEmptyH = 30.f;
std::vector<MRow> music_rows(const App& a) {
    std::vector<MRow> v;
    float y = 0;
    for (int s = 0; s < (int)a.music.size(); ++s) {
        v.push_back({s, -1, y, kSeriesH});
        y += kSeriesH + 6.f;
        for (int t = 0; t < (int)a.music[s].tracks.size(); ++t) { v.push_back({s, t, y, kTrackH}); y += kTrackH + 4.f; }
        if (a.music[s].tracks.empty()) y += kEmptyH;
        y += 14.f;
    }
    return v;
}
float music_height(const App& a) {
    const auto v = music_rows(a);
    if (v.empty()) return 0;
    const MRow& l = v.back();
    return l.y + l.h + (l.t < 0 && a.music[l.s].tracks.empty() ? 6.f + kEmptyH : 0.f) + 14.f;
}
const MusicSeries* music_series_at(const App& a) {   // the series of the row the cursor is on
    if (!is_music(a) || !a.inst_grid) return nullptr;
    const auto v = music_rows(a);
    if (a.inst_sel < 0 || a.inst_sel >= (int)v.size()) return nullptr;
    return &a.music[v[a.inst_sel].s];
}
const MusicTrack* music_track_at(const App& a) {
    if (!is_music(a) || !a.inst_grid) return nullptr;
    const auto v = music_rows(a);
    if (a.inst_sel < 0 || a.inst_sel >= (int)v.size() || v[a.inst_sel].t < 0) return nullptr;
    return &a.music[v[a.inst_sel].s].tracks[v[a.inst_sel].t];
}
void ensure_music_visible(App& a);

Grid grid_layout(const App& a) {
    Grid g;
    if (a.cat < 0 || a.cat >= (int)a.inst.size() || !(a.inst[a.cat].pictures || a.inst[a.cat].colours)) return g;
    const InstCat& c = a.inst[a.cat];
    const InstPanel p = inst_panel(a);
    const bool list = c.colours;   // the colour mods: one row each (no picture), 4 px apart
    const float gap = list ? 4.f : 12.f, min_w = 196.f;
    const int cols = list ? 1 : std::max(1, int((p.gx1 - p.lx + gap) / (min_w + gap)));
    const float cw = std::floor((p.gx1 - p.lx - gap * (cols - 1)) / cols);
    g.pic_h = list ? 0.f : std::floor(cw * 9.f / 16.f);
    const float ch = list ? kColourH : g.pic_h + kNameH;
    const bool strips = show_strips(a, c), only = hidden_filter(a, c);   // the costumes: their outfits' rows
    float y = 0;
    for (int gi = 0; gi < (int)c.groups.size(); ++gi) {
        const InstGroup& gr = c.groups[gi];
        std::vector<int> shown;   // its cards on the page (V: those with a hidden outfit)
        for (int ei = 0; ei < (int)gr.entries.size(); ++ei) if (!only || hidden_count(a, gr.entries[ei])) shown.push_back(ei);
        if (shown.empty()) continue;
        const int n = (int)shown.size();
        if (gr.kind != InstGroup::Flat) { g.heads.push_back({y, gi, n}); y += kHeadH; }
        for (int r0 = 0; r0 < n; r0 += cols) {   // a line of cards: as tall as its card with the most outfit rows
            const int r1 = std::min(n, r0 + cols);
            float rh = ch;
            if (strips) {
                float sh = 0;
                for (int k = r0; k < r1; ++k) sh = std::max(sh, strip_h(gr.entries[shown[k]]));
                rh += sh;
            }
            for (int k = r0; k < r1; ++k) {
                const float x = p.lx + (k - r0) * (cw + gap);
                g.cells.push_back({D2D1::RectF(x, y, x + cw, y + rh), gi, shown[k]});
            }
            y += rh + (r1 < n ? gap : 18.f);
        }
    }
    g.height = y;
    return g;
}

// The outfit row the cursor is on, in the card at cell (the costume categories): its row, -1 when the card has none
int out_row_of(const App& a, const Grid& g, int cell) {
    if (cell < 0 || cell >= (int)g.cells.size()) return -1;
    const InstEntry& e = a.inst[a.cat].groups[g.cells[cell].group].entries[g.cells[cell].entry];
    if (e.outs.empty()) return -1;
    return a.out_cell == cell ? std::max(0, std::min(a.out_row, (int)e.outs.size() - 1)) : 0;
}
// The outfit under the cursor (an index in App::show), -1 none
int out_index(const App& a) {
    if (!show_page(a) || !a.inst_grid) return -1;
    const Grid g = grid_layout(a);
    const int row = out_row_of(a, g, a.inst_sel);
    if (row < 0) return -1;
    return a.inst[a.cat].groups[g.cells[a.inst_sel].group].entries[g.cells[a.inst_sel].entry].outs[row];
}
// Where an outfit row is (the grid's own y)
float out_top(const Grid& g, const D2D1_RECT_F& cell, int row) { return cell.top + g.pic_h + kNameH + kStripTop + row * (kOutH + kOutGap); }

void ensure_cell_visible(App& a, const Grid& g) {
    if (is_music(a)) { ensure_music_visible(a); return; }
    if (a.inst_sel < 0 || a.inst_sel >= (int)g.cells.size()) return;
    const InstPanel p = inst_panel(a);
    const D2D1_RECT_F& r = g.cells[a.inst_sel].r;
    const float view = p.bottom - p.y0, top = r.top - kHeadH - 2.f;   // with its section's heading when it is right above
    if (r.bottom + 10.f > a.panel_scroll + view) a.panel_scroll = r.bottom + 10.f - view;
    if (top < a.panel_scroll) a.panel_scroll = std::max(0.f, top);
    const int row = show_page(a) ? out_row_of(a, g, a.inst_sel) : -1;
    if (row > 0) {   // a card taller than the view: its outfit row under the cursor stays in sight
        const float oy = out_top(g, r, row);
        if (oy + kOutH + 10.f > a.panel_scroll + view) a.panel_scroll = oy + kOutH + 10.f - view;
        if (oy - 10.f < a.panel_scroll) a.panel_scroll = std::max(0.f, oy - 10.f);
    }
}

// Right from the categories: the cursor goes into the grid
void enter_grid(App& a) {
    const Grid g = grid_layout(a);
    const int n = is_music(a) ? (int)music_rows(a).size() : (int)g.cells.size();
    if (!n) return;
    a.inst_grid = true;
    a.inst_sel = std::max(0, std::min(a.inst_sel, n - 1));
    a.sel_t0 = now_s();
    ensure_cell_visible(a, g);
    invalidate(a);
}

void leave_grid(App& a) {
    a.inst_grid = false;
    a.sel_t0 = now_s();
    invalidate(a);
}

// The arrows in the grid. Left from the first column: back to the categories.
void move_cell(App& a, int dx, int dy) {
    a.inst_multi.clear();   // an arrow chooses one card again
    if (is_music(a)) {   // up and down through the rows; left and right are the track's series (music_shift)
        const int n = (int)music_rows(a).size();
        if (!n) { leave_grid(a); return; }
        if (dx < 0) { leave_grid(a); return; }
        const int i = std::max(0, std::min(n - 1, a.inst_sel + dy));
        if (i != a.inst_sel) a.sel_t0 = now_s();
        a.inst_sel = i;
        ensure_music_visible(a);
        invalidate(a);
        return;
    }
    const Grid g = grid_layout(a);
    const int n = (int)g.cells.size();
    if (!n) { leave_grid(a); return; }
    int i = std::max(0, std::min(a.inst_sel, n - 1));
    const D2D1_RECT_F cur = g.cells[i].r;
    auto outs_of = [&](int k) { return (int)a.inst[a.cat].groups[g.cells[k].group].entries[g.cells[k].entry].outs.size(); };
    if (dy && show_page(a)) {   // up and down go through a card's outfit rows first
        const int row = std::max(0, out_row_of(a, g, i)), rows = outs_of(i);
        if ((dy > 0 && row + 1 < rows) || (dy < 0 && row > 0)) {
            a.out_cell = i;
            a.out_row = row + dy;
            a.sel_t0 = now_s();
            ensure_cell_visible(a, g);
            invalidate(a);
            return;
        }
    }
    if (dx) {
        const int j = i + dx;
        if (j >= 0 && j < n && g.cells[j].r.top == cur.top && g.cells[j].group == g.cells[i].group) i = j;
        else if (dx < 0) { leave_grid(a); return; }
    } else {
        // the nearest cell of the row above or below (the next section's when this one ends)
        int best = -1;
        for (int j = i + dy; j >= 0 && j < n; j += dy) {
            const GridCell& c = g.cells[j];
            if (c.r.top == cur.top) continue;
            if (best >= 0 && c.r.top != g.cells[best].r.top) break;
            if (best < 0 || std::fabs(c.r.left - cur.left) < std::fabs(g.cells[best].r.left - cur.left)) best = j;
        }
        if (best >= 0) i = best;
    }
    if (i != a.inst_sel) {
        a.sel_t0 = now_s();
        a.out_cell = i;   // up into a card: its last outfit row; else its first
        a.out_row = dy < 0 ? std::max(0, outs_of(i) - 1) : 0;
    }
    a.inst_sel = i;
    ensure_cell_visible(a, g);
    invalidate(a);
}

// The bitmaps belong to a render target: released with it (the pictures still being read stay asked for)
void drop_pictures(App& a, bool all) {
    for (auto it = a.pics.begin(); it != a.pics.end();) {
        release(it->second.bmp);
        if (all || it->second.state != Pic::Loading) it = a.pics.erase(it);
        else ++it;
    }
}

// The zips the updates keep (SF6_Update_data\\downloads): O on the Options page, Explorer with the newest one selected
bool has_kept_zip(const App& a) {
    return !a.game_dir.empty() && !sf6up::newest_download(sf6up::Paths(a.game_dir)).empty();
}
void show_zip(App& a) {
    if (has_kept_zip(a)) sf6up::show_downloads(sf6up::Paths(a.game_dir));
}

void set_page(App& a, int page);
// ---------------------------------------------------------------------------------------------
// The Help section (a tab of the header): the player's guide (guide.hpp), in the Manager's language. Level 0: the hero, the Support block and the chapter cards,
// 1: the pages of a chapter, 2: a page. Esc / Backspace / Back go one level up, then to the Home tab.
// ---------------------------------------------------------------------------------------------
void set_page(App& a, int page);

// The guide in the language of the moment (English when the pack has no such language); the page open stays open
std::wstring g_help_game;   // the game folder of the moment (its online.json is Disable Online's)
void help_sync(App& a) {
    g_help_game = a.game_dir;
    if (a.help_code == language() && !a.help.pages.empty()) return;
    std::string page, chapter;
    if (!a.help.pages.empty()) {
        if (a.help_level == 2 && a.help_page < (int)a.help.pages.size()) page = a.help.pages[a.help_page].id;
        if (a.help_ch < (int)a.help.chapters.size()) chapter = a.help.chapters[a.help_ch].id;
    }
    {   // the pictures: downloaded on demand into <settings folder>\guide_pics, never while the game folder's online.json says Disable Online
        static bool started = false;
        if (!started) {
            started = true;
            guide::pics_init(settings_dir() + L"\\guide_pics", [] { return !guide::online_disabled(g_help_game); });
        }
    }
    guide::Doc d;
    if (!guide::load(language(), d) && !guide::load("en", d)) return;
    a.help = std::move(d);
    a.help_code = language();
    a.help_ps = settings_value("help_pad") == "ps";
    a.help_t.clear();
    if (!chapter.empty()) {
        auto c = a.help.chapter_by_id.find(chapter);
        a.help_ch = c == a.help.chapter_by_id.end() ? 0 : c->second;
    }
    if (!page.empty()) {
        auto p = a.help.page_by_id.find(page);
        if (p != a.help.page_by_id.end()) a.help_page = p->second;
        else a.help_level = std::min(a.help_level, 1);
    }
    a.help_ch = std::min(a.help_ch, (int)a.help.chapters.size() - 1);
}

void help_enter(App& a) {
    a.help_level = 0; a.help_ch = 0; a.help_page = 0;
    a.help_scroll = 0; a.help_focus = -1; a.help_want = "*"; a.help_zoom = -1; a.help_reveal = false;
}

void help_open_chapter(App& a, int ci) {
    if (ci < 0 || ci >= (int)a.help.chapters.size()) return;
    a.help_level = 1; a.help_ch = ci; a.help_scroll = 0; a.help_focus = -1; a.help_want = "*"; a.help_zoom = -1;
    invalidate(a);
}

void help_open_page(App& a, int flat) {
    if (flat < 0 || flat >= (int)a.help.pages.size()) return;
    a.help_level = 2; a.help_page = flat; a.help_ch = a.help.pages[flat].chapter;
    a.help_scroll = 0; a.help_focus = -1; a.help_want.clear(); a.help_zoom = -1;
    invalidate(a);
}

void help_pad_toggle(App& a) {
    a.help_ps = !a.help_ps;
    save_settings_value("help_pad", a.help_ps ? "ps" : "xb");
    invalidate(a);
}

// Back: closes the full-size picture, then one level up (the focus goes back to the card it came from), then the Home tab
void help_back(App& a) {
    if (a.help_zoom >= 0) { a.help_zoom = -1; invalidate(a); return; }
    if (a.help_level == 2) {
        a.help_want = "#" + a.help.pages[a.help_page].id;
        a.help_level = 1; a.help_scroll = 0; a.help_focus = -1; a.help_reveal = true; invalidate(a);
    } else if (a.help_level == 1) {
        a.help_want = "#" + a.help.chapters[std::min(a.help_ch, (int)a.help.chapters.size() - 1)].id;
        a.help_level = 0; a.help_scroll = 0; a.help_focus = -1; a.help_reveal = true; invalidate(a);
    } else set_page(a, 4);
}

// A target: "#id" opens that page (or chapter), an https address opens in the browser, "@back", "@pad", "@zoom:N"
void help_target(App& a, const std::string& url) {
    if (url.compare(0, 8, "https://") == 0) {
        ShellExecuteW(a.hwnd, L"open", from_utf8(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }
    if (url == "@back") { help_back(a); return; }
    if (url == "@pad") { help_pad_toggle(a); return; }
    if (url.compare(0, 6, "@zoom:") == 0) { a.help_zoom = std::max(0, atoi(url.c_str() + 6)); invalidate(a); return; }
    if (url.empty() || url[0] != '#') return;
    const std::string id = url.substr(1);
    if (auto p = a.help.page_by_id.find(id); p != a.help.page_by_id.end()) help_open_page(a, p->second);
    else if (auto c = a.help.chapter_by_id.find(id); c != a.help.chapter_by_id.end()) help_open_chapter(a, c->second);
    else if (id == "top") { a.help_level = 0; a.help_scroll = 0; a.help_focus = -1; a.help_want = "*"; invalidate(a); }
}

void help_step(App& a, int dir) {   // Previous / Next page, in the reading order of the guide
    if (a.help_level != 2) return;
    const int n = a.help_page + dir;
    if (n >= 0 && n < (int)a.help.pages.size()) help_open_page(a, n);
}

// The key target after `from` in a direction (0 left, 1 right, 2 up, 3 down), by where the targets are on the screen: the nearest one that lies
// that way, a target on the same row / column preferred. -1: none that way.
int help_neighbor(const std::vector<App::HelpTarget>& t, int from, int dir) {
    if (from < 0 || from >= (int)t.size()) return -1;
    const D2D1_RECT_F& c = t[from].r;
    const float cx = (c.left + c.right) / 2, cy = (c.top + c.bottom) / 2;
    int best = -1;
    float best_score = 1e30f;
    for (int i = 0; i < (int)t.size(); ++i) {
        if (i == from) continue;
        const D2D1_RECT_F& r = t[i].r;
        const float rx = (r.left + r.right) / 2, ry = (r.top + r.bottom) / 2;
        const bool horiz = dir == 0 || dir == 1;
        const float along = horiz ? (dir == 1 ? rx - cx : cx - rx) : (dir == 3 ? ry - cy : cy - ry);   // how far that way (centres)
        const float across = horiz ? std::fabs(ry - cy) : std::fabs(rx - cx);                            // how far off the line
        if (along <= 4.f) continue;
        const float score = along + 4.f * across;   // the same row / column wins over a diagonal one
        if (score < best_score) { best_score = score; best = i; }
    }
    return best;
}

// An arrow key: the focus moves to the neighbour card / link / button. Returns false when nothing is there to move to (the caller scrolls)
bool help_arrow(App& a, int dir) {
    if (a.help_t.empty()) return false;
    if (a.help_focus < 0 || a.help_focus >= (int)a.help_t.size()) {
        a.help_focus = -1;
        return false;
    }
    const int n = help_neighbor(a.help_t, a.help_focus, dir);
    if (n < 0) return false;
    a.help_focus = n;
    a.help_reveal = true;
    invalidate(a);
    return true;
}

void help_tab(App& a, int d) {   // Tab / Shift+Tab: the next / the previous target, round
    const int n = (int)a.help_t.size();
    if (!n) return;
    a.help_focus = a.help_focus < 0 ? (d > 0 ? 0 : n - 1) : (a.help_focus + d + n) % n;
    a.help_reveal = true;
    invalidate(a);
}

void help_activate(App& a) {
    if (a.help_focus >= 0 && a.help_focus < (int)a.help_t.size()) {
        const std::string u = a.help_t[a.help_focus].url;
        help_target(a, u);
    }
}

// Q / E: the tab before / after, in the tabs' order, round
void step_page(App& a, int dir) {
    int pos = 0;
    for (int k = 0; k < kStepPages; ++k) if (kTabOrder[k] == a.page) pos = k;
    set_page(a, kTabOrder[((pos + dir) % kStepPages + kStepPages) % kStepPages]);
}

void set_page(App& a, int page) {
    if (page < 0 || page >= kPages) return;   // 0: To install, 1: Installed, 2: Options, 3: Crash report, 4: Home
    if (page == a.page || a.crop.on) return;   // the crop tool is left by its own keys (save or cancel)
    if (a.page == 8 && a.un_busy) return;      // the uninstall's run: its page stays until it is over
    if (a.page == 9) hb_flush(a);              // Hitbox Colours: a held key's change is written before the page goes
    ctx_close(a);
    if (a.page == 1) finalize_removals(a);       // leaving the Installed page: what was removed goes to the Recycle Bin now
    a.edit = 0;
    a.page = page;
    a.home_list = false;
    a.home_news = false;
    a.back_page = 5;
    a.drop_lines.clear();
    a.lost_focus = -1;
    a.lost_note = Msg();
    if (page == 1 || page == 4) reload_reinstall(a);
    if (page == 6) { help_sync(a); help_enter(a); }
    if (page == 7) {   // Support me: the first link (Patreon) has the keys at first
        a.help_level = 0; a.help_zoom = -1; a.help_scroll = 0; a.help_focus = -1; a.help_t.clear();
        a.help_want = support_link(0) ? to_utf8(support_link(0)->url) : std::string();
    }
    if (page == 5) { a.crash = crash_look(a.game_dir); a.more_msg = Msg(); a.more_err = false; }
    if (page == 8) un_enter(a);
    if (page == 9) hb_enter(a);
    if (page == 3) { a.crash = crash_look(a.game_dir); a.crash_signed = crash_signin(a.game_dir).ok; }
    a.inst_grid = false;
    a.panel_scroll = 0;
    a.sel_t0 = now_s();
    if (page == 1) scan_installed(a);
    if (page == 2) a.kept_zip = has_kept_zip(a);
    invalidate(a);
}

// Back (the header's, Esc, the footer's): More goes to the Home, another page to where it was opened from
void go_back(App& a) {
    if (a.page == 6) help_back(a);                       // Help: the full-size picture, a level up, then the gear's page
    else if (a.page == 2 || a.page == 3 || a.page == 8 || a.page == 9) set_page(a, 5);   // Options, Crash report, Uninstall, Hitbox Colours: the gear's page
    else if (a.page != 4) set_page(a, 4);               // Add mods, Installed, More: the Home
}

void more_check(App& a) {
    a.more_msg = Msg();
    if (a.up_busy == 2 || a.home_wait) return;
    a.check_asked = true;
    queue_update_check(a, true);   // already looking up (up_busy 1): its answer is the one said
    invalidate(a);
}

// ---- the tutorial: four steps over the real pages, shown at the first start ----
constexpr int kTourSteps = 4;
void tour_show(App& a, int step) {
    static const int pages[kTourSteps] = { 4, 0, 1, 4 };   // the Home's button, Add mods, Installed, the Help tab
    if (step < 0) return;
    if (step >= kTourSteps) {   // over, or skipped: never again by itself
        a.tour = -1;
        save_settings_value("tour", "done");
        set_page(a, 4);
    } else {
        a.tour = step;
        set_page(a, pages[step]);
    }
    invalidate(a);
}

void more_activate(App& a, int row) {
    static const int pages[MORE_ROWS] = { 3, 2, 9, -1, -1, 8 };   // Crash report, Options, Hitbox Colours, (Check for updates), (the tutorial), Uninstall
    if (row < 0 || row >= MORE_ROWS) return;
    a.more_sel = row;
    if (row == MORE_CHECK) more_check(a);
    else if (row == MORE_TOUR) tour_show(a, 0);
    else set_page(a, pages[row]);
}

// The Options page's Language row: the next or the previous language (they wrap), shown at once and remembered
void change_language(App& a, int dir) {
    set_language_index((language_index() + dir + kLangCount) % kLangCount);
    make_fonts();
    save_settings_language(language());
    if (a.hwnd) SetWindowTextW(a.hwnd, T(T_TITLE).c_str());
    a.sel_t0 = now_s();
    invalidate(a);
}

void select_category(App& a, int i) {
    if (a.inst.empty()) return;
    i = std::max(0, std::min(i, (int)a.inst.size() - 1));
    if (i != a.cat) { a.panel_scroll = 0; a.sel_t0 = now_s(); a.inst_sel = 0; a.inst_multi.clear(); a.out_cell = -1; }   // a choice belongs to its category
    a.cat = i;
    a.inst_grid = false;
    invalidate(a);
}

// The selected category's folder, in Explorer; the cursor on a mod's picture: its folder, the mod selected there
void open_category(App& a) {
    if (a.hwnd && is_music(a)) {   // the series' folder, or the track selected in it
        const std::wstring root = a.game_dir + L"\\" + kMusicDir;
        CreateDirectoryW(long_path_w(a.game_dir + L"\\reframework").c_str(), nullptr);
        CreateDirectoryW(long_path_w(root).c_str(), nullptr);
        const MusicSeries* s = music_series_at(a);
        const MusicTrack* t = music_track_at(a);
        const std::wstring dir = s && !s->folder.empty() ? root + L"\\" + s->folder : root;
        if (t) {
            const std::wstring arg = L"/select,\"" + dir + L"\\" + t->file + L"\"";
            ShellExecuteW(a.hwnd, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL);
        } else {
            ShellExecuteW(a.hwnd, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
        return;
    }
    if (!a.hwnd || a.cat < 0 || a.cat >= (int)a.inst.size() || !a.inst[a.cat].present) return;
    if (a.inst_grid) {
        const InstCat& c = a.inst[a.cat];
        const Grid g = grid_layout(a);
        if (a.inst_sel >= 0 && a.inst_sel < (int)g.cells.size()) {
            const InstGroup& gr = c.groups[g.cells[a.inst_sel].group];
            const std::wstring p = entry_path(a, c, gr, gr.entries[g.cells[a.inst_sel].entry]);
            if (c.fluffy && GetFileAttributesW(long_path_w(p).c_str()) == INVALID_FILE_ATTRIBUTES) return;   // Fluffy moved since
            const std::wstring arg = L"/select,\"" + p + L"\"";
            ShellExecuteW(a.hwnd, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL);
            return;
        }
    }
    std::wstring dir = a.game_dir + L"\\reframework\\" + a.inst[a.cat].dir;
    if (a.inst[a.cat].fluffy) {   // where the first of its mods is
        if (a.inst[a.cat].groups.empty()) return;
        const std::wstring& p = a.inst[a.cat].groups[0].entries[0].path;
        dir = p.substr(0, p.find_last_of(L'\\'));
    }
    ShellExecuteW(a.hwnd, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

// The cursor on a mod's picture in one of the two costume categories: N moves it to the other one
bool nsfw_movable(const App& a) {
    if (a.page != 1 || !a.inst_grid || a.cat < 0 || a.cat >= (int)a.inst.size()) return false;
    const std::wstring& d = a.inst[a.cat].dir;
    return (d == L"costume_mods" || d == L"costume_mods_nsfw") && a.inst_sel >= 0 && a.inst_sel < (int)grid_layout(a).cells.size();
}

// N: the selected costume goes to the other costume folder (costume_mods <-> costume_mods_nsfw), same character folder, by a
// rename. The cursor stays in the category, on the cell that takes the moved one's place (the categories when none is left);
// the footer's note says where it went, or why it did not move (nothing changed then).
void move_nsfw_selected(App& a) {
    if (!nsfw_movable(a)) return;
    const InstCat& c = a.inst[a.cat];
    const GridCell gc = grid_layout(a).cells[a.inst_sel];
    const InstGroup& gr = c.groups[gc.group];
    const MoveResult r = move_costume_root(a.game_dir, c.dir == L"costume_mods_nsfw", gr.folder, gr.entries[gc.entry].name);
    a.inst_note_error = !r.ok;
    a.inst_note = r.ok ? Msg{T_NOTE_MOVED, {to_utf8(r.dest.substr(0, r.dest.find_last_of(L'\\')))}} : r.error;
    if (r.ok) {
        scan_installed(a);
        const Grid g = grid_layout(a);
        if (g.cells.empty()) a.inst_grid = false;
        else {
            a.inst_sel = std::min(a.inst_sel, (int)g.cells.size() - 1);
            ensure_cell_visible(a, g);
        }
    }
    a.sel_t0 = now_s();
    invalidate(a);
}

void note(App& a, const Msg& m, bool error);

// An outfit's name (its row, the footer's note): as the game lists it; in a mod for several characters, its fighter first when
// the name lacks it
std::string outfit_name(const InstGroup& g, const ShowEntry& s) {
    std::string n = s.outfit.empty() ? s.key : s.outfit;
    if (g.kind != InstGroup::Character && !s.fighter.empty()) {
        std::string ln = n, lf = s.fighter;
        for (auto& ch : ln) ch = (char)tolower((unsigned char)ch);
        for (auto& ch : lf) ch = (char)tolower((unsigned char)ch);
        if (ln.find(lf) == std::string::npos) n = s.fighter + ": " + n;
    }
    return n;
}

// An outfit switched between Shown and Hidden in the game (the costume categories): the row of the card at cell (row -1: the
// cursor's row of that card; cell -1: the cursor's card). The cursor goes there. The file is read again first (the game may
// have written it since), then only that outfit's show= changes (show_set) and the file is replaced in one move; the footer
// says what it does in the game, or why nothing changed.
void show_toggle(App& a, int cell, int row) {
    if (!show_page(a)) return;
    Grid g = grid_layout(a);
    if (cell < 0) {
        if (!a.inst_grid) return;
        cell = a.inst_sel;
    }
    if (cell < 0 || cell >= (int)g.cells.size()) return;
    const InstGroup& gr = a.inst[a.cat].groups[g.cells[cell].group];
    const InstEntry& e = gr.entries[g.cells[cell].entry];
    if (row < 0) row = a.out_cell == cell ? a.out_row : 0;
    if (a.inst_sel != cell || !a.inst_grid) a.sel_t0 = now_s();
    a.inst_multi.clear();
    a.inst_grid = true;
    a.inst_sel = cell;
    a.out_cell = cell;
    a.out_row = std::max(0, std::min(row, (int)e.outs.size() - 1));
    invalidate(a);
    if (e.outs.empty()) return;
    if (a.fluffy_only && a.inst[a.cat].fluffy) { note(a, {T_NOTE_FLUFFY_HELD, {}}, false); return; }   // all hidden by the row above the grid
    const ShowEntry s = a.show[e.outs[a.out_row]];   // copies: show_load makes the lists again
    const std::string name = outfit_name(gr, s);
    const bool to = !s.shown;
    const std::wstring file = a.game_dir + L"\\" + kCostumeSlotsIniRel;
    std::string text;
    unsigned long err = 0;
    const ShowFile rf = show_read_file(file, text, &err);
    if (rf == ShowFile::Failed) { note(a, {T_SHOW_FAILED, {win_error(err)}}, true); return; }
    if (rf == ShowFile::Missing || !show_set(text, s.key, to)) {   // the game wrote the file again without it: nothing written
        show_load(a);
        note(a, {T_SHOW_GONE, {}}, true);
        return;
    }
    if (const unsigned long we = show_write_file(file, text)) { note(a, {T_SHOW_FAILED, {win_error(we)}}, true); return; }
    show_load(a);
    g = grid_layout(a);   // V (hidden only): a card shown again leaves the page
    if (g.cells.empty()) a.inst_grid = false;
    else {
        a.inst_sel = std::min(a.inst_sel, (int)g.cells.size() - 1);
        ensure_cell_visible(a, g);
    }
    note(a, {to ? T_NOTE_SHOWN : T_NOTE_HIDDEN, {name}}, false);
}

// R in Fluffy's category, or a click on its row: Fluffy's mods only replace the game's outfits (their own outfits all hidden), or
// each keeps its own Shown / Hidden. Only that line of costume_mods\settings.ini is written.
void fluffy_only_toggle(App& a) {
    if (!fluffy_page(a)) return;
    const std::wstring file = a.game_dir + L"\\" + kCostumeSettingsRel;
    std::string text;
    unsigned long err = 0;
    if (show_read_file(file, text, &err) == ShowFile::Failed) { note(a, {T_FLUFFY_FAILED, {win_error(err)}}, true); return; }
    const bool to = !show_replace_only(text);
    if (const unsigned long we = show_write_file(file, show_with_replace_only(text, to))) { note(a, {T_FLUFFY_FAILED, {win_error(we)}}, true); return; }
    scan_installed(a);   // (Off without a mod of Fluffy's left: the category goes)
    if (grid_layout(a).cells.empty()) a.inst_grid = false;
    note(a, {to ? T_NOTE_FLUFFY_ON : T_NOTE_FLUFFY_OFF, {}}, false);
}

// V: only the mods with a hidden outfit, or all of them again
void hidden_only_toggle(App& a) {
    if (!show_page(a) || !a.show_file) return;
    a.hidden_only = !a.hidden_only;
    a.panel_scroll = 0;
    a.inst_multi.clear();
    a.inst_sel = 0;
    a.out_cell = -1;
    if (grid_layout(a).cells.empty()) a.inst_grid = false;
    a.sel_t0 = now_s();
    invalidate(a);
}

// ---- Installed: removing mods (mod_remove.hpp): at once, an Undo instead of a question, then the Recycle Bin ----

std::wstring cell_path(const App& a, const Grid& g, int i) {
    const GridCell& gc = g.cells[i];
    const InstCat& c = a.inst[a.cat];
    const InstGroup& gr = c.groups[gc.group];
    return entry_path(a, c, gr, gr.entries[gc.entry]);
}
std::wstring cell_title(const App& a, const Grid& g, int i) {
    const GridCell& gc = g.cells[i];
    return mod_clean_name(a.inst[a.cat].groups[gc.group].entries[gc.entry].name);
}
bool in_multi(const App& a, const std::wstring& p) { return !p.empty() && std::find(a.inst_multi.begin(), a.inst_multi.end(), p) != a.inst_multi.end(); }

// The removable categories: the pictures' cards, the colour mods' rows, the Music's rows (a track, a series). The "items" are the
// cells of the grid, or the Music's rows (music_rows).
bool removable_page(const App& a) {
    if (a.page != 1 || a.cat < 0 || a.cat >= (int)a.inst.size()) return false;
    const InstCat& c = a.inst[a.cat];
    if (c.fluffy) return false;   // Fluffy's own: turned off or removed in Fluffy
    return c.pictures || c.colours || (c.music && !a.game_dir.empty());
}
int item_count(const App& a, const Grid& g) { return is_music(a) ? (int)music_rows(a).size() : (int)g.cells.size(); }
// What a removal takes: a card / a colour mod (its file or folder), a track (its one file or folder: the loader reads nothing else
// of it), a series (its folder, with what is in it). "": nothing (the default series is music_mods itself: it stays).
std::wstring item_path(const App& a, const Grid& g, int i) {
    if (!is_music(a)) return i >= 0 && i < (int)g.cells.size() ? cell_path(a, g, i) : std::wstring();
    const auto v = music_rows(a);
    if (i < 0 || i >= (int)v.size()) return std::wstring();
    const MusicSeries& s = a.music[v[i].s];
    const std::wstring root = a.game_dir + L"\\" + kMusicDir;
    if (v[i].t >= 0) return root + (s.folder.empty() ? std::wstring() : L"\\" + s.folder) + L"\\" + s.tracks[v[i].t].file;
    return s.folder.empty() ? std::wstring() : root + L"\\" + s.folder;
}
std::wstring item_title(const App& a, const Grid& g, int i) {
    if (!is_music(a)) return cell_title(a, g, i);
    const auto v = music_rows(a);
    if (i < 0 || i >= (int)v.size()) return std::wstring();
    const MusicSeries& s = a.music[v[i].s];
    if (v[i].t < 0) return s.folder;
    const MusicTrack& t = s.tracks[v[i].t];
    return t.title.title.empty() ? mod_clean_name(t.file) : from_utf8(t.title.title);
}
// Where an item sits in the panel's own coordinates (the part that scrolls): a card, a colour row, a Music row
D2D1_RECT_F item_rect(const App& a, const Grid& g, int i) {
    if (!is_music(a)) return g.cells[i].r;
    const InstPanel ip = inst_panel(a);
    const MRow r = music_rows(a)[i];
    return D2D1::RectF(ip.lx + (r.t < 0 ? 0.f : 30.f), r.y, ip.gx1, r.y + r.h);
}

// The items a removal that started on `clicked` (-1: the keyboard's) acts on: the chosen ones when it is one of them. Only what can
// be removed: the default series' row is left out.
std::vector<int> removal_cells(const App& a, int clicked) {
    std::vector<int> v;
    if (!removable_page(a)) return v;
    const Grid g = grid_layout(a);
    const int n = item_count(a, g);
    if (clicked >= 0 && clicked < n && !in_multi(a, item_path(a, g, clicked))) {
        if (!item_path(a, g, clicked).empty()) v.push_back(clicked);
        return v;
    }
    if (!a.inst_multi.empty()) {
        for (int i = 0; i < n; ++i) if (in_multi(a, item_path(a, g, i))) v.push_back(i);
        return v;
    }
    const int i = clicked >= 0 ? clicked : a.inst_grid ? a.inst_sel : -1;
    if (i >= 0 && i < n && !item_path(a, g, i).empty()) v.push_back(i);
    return v;
}

// The removal is final: the Recycle Bin (the Windows question when it cannot), then the paks built without them
void finalize_removals(App& a) {
    if (a.undo_items.empty()) return;
    if (a.hwnd) KillTimer(a.hwnd, 8);
    std::vector<HeldMod> items, kept;
    items.swap(a.undo_items);
    a.undo_names.clear();
    const double t_bin = step_clock();
    mods_recycle(a.hwnd, a.game_dir, items, kept);
    {
        char t[96];
        snprintf(t, sizeof t, "remove: %zu mod(s) to the Recycle Bin in %.0f ms (%zu kept)", items.size(), (step_clock() - t_bin) * 1000.0,
                 kept.size());
        step_log(t);
    }
    if (!kept.empty()) {
        const std::wstring n = mod_clean_name(kept[0].orig.substr(kept[0].orig.find_last_of(L'\\') + 1));
        scan_installed(a);
        note(a, {T_I_NOT_BIN, {to_utf8(kept.size() > 1 ? n + L" (+" + std::to_wstring(kept.size() - 1) + L")" : n)}}, true);
    }
    // The paks are built from the outfits, stages, UI, title screens and added music; the colour mods are read from their folder
    // (no pak): a removal that took colour mods only asks for no build.
    bool paked = false;
    for (auto& h : items) {
        bool back = false;
        for (auto& k : kept) back = back || k.orig == h.orig;
        if (!back && lower_w(h.orig).find(L"\\reframework\\color_mods\\") == std::wstring::npos) paked = true;
    }
    if (paked && a.hwnd && !a.game_dir.empty()) pak_build_request(a.hwnd, a.game_dir, "mods removed");
    invalidate(a);
}

void remove_cells(App& a, const std::vector<int>& cells) {
    if (!removable_page(a)) return;   // never a file of Fluffy's
    if (cells.empty() || a.game_dir.empty()) return;
    const Grid g = grid_layout(a);
    struct One { std::wstring path, name, series; };   // series: the folder when it is a Music series that goes
    std::vector<One> list;
    const int total = item_count(a, g);
    int first = total;
    const auto rows = is_music(a) ? music_rows(a) : std::vector<MRow>();
    for (int i : cells) {
        const std::wstring p = item_path(a, g, i);
        if (i < 0 || i >= total || p.empty()) continue;
        list.push_back({p, item_title(a, g, i), !rows.empty() && rows[i].t < 0 ? a.music[rows[i].s].folder : std::wstring()});
        first = std::min(first, i);
    }
    // a series chosen with some of its tracks: the series' folder takes them (held once)
    for (size_t k = list.size(); k-- > 0;)
        for (size_t j = 0; j < list.size(); ++j)
            if (j != k && lower_w(list[k].path).compare(0, list[j].path.size() + 1, lower_w(list[j].path) + L"\\") == 0) { list.erase(list.begin() + k); break; }
    if (list.empty()) return;
    finalize_removals(a);   // an earlier removal still waiting for its Undo: final now (one Undo at a time, as in any Mac app)
    std::vector<HeldMod> held;
    std::vector<std::wstring> names;
    std::wstring busy;
    int busy_n = 0;
    bool series_held = false;
    for (auto& o : list) {
        HeldMod h;
        std::string why;
        if (mod_hold(a.game_dir, o.path, h, why)) {
            held.push_back(h);
            names.push_back(o.name);
            if (!o.series.empty()) {   // what the To install list had put in that series goes to the default one
                series_held = true;
                for (auto& it : a.items) if (_wcsicmp(it.series.c_str(), o.series.c_str()) == 0) { it.series.clear(); apply_series(it); }
            }
        } else { if (!busy_n) busy = o.name; ++busy_n; }
    }
    a.inst_multi.clear();
    scan_installed(a);
    if (series_held) refresh_exists(a);
    const Grid g2 = grid_layout(a);
    const int total2 = item_count(a, g2);
    if (!total2) a.inst_grid = false;
    else { a.inst_sel = std::min(first, total2 - 1); ensure_cell_visible(a, g2); }
    a.sel_t0 = now_s();
    if (!held.empty()) {
        a.undo_items = held;
        a.undo_names = names;
        if (a.hwnd) SetTimer(a.hwnd, 8, 8000, nullptr);   // the Undo bar stays 8 seconds, then the removal is final
    }
    if (busy_n) note(a, {T_I_IN_USE, {to_utf8(busy_n > 1 ? busy + L" (+" + std::to_wstring(busy_n - 1) + L")" : busy)}}, true);
    else if (!held.empty() && a.game_running) note(a, {T_I_REMOVED_RUNNING, {}}, false);
    invalidate(a);
}

// Undo (the bar's button, Ctrl+Z): the mods are back exactly where they were, chosen again
void undo_removal(App& a) {
    if (a.undo_items.empty()) return;
    if (a.hwnd) KillTimer(a.hwnd, 8);
    std::vector<HeldMod> items;
    items.swap(a.undo_items);
    a.undo_names.clear();
    std::vector<std::wstring> back;
    std::wstring failed;
    for (size_t k = items.size(); k-- > 0;) {
        std::string why;
        if (mod_unhold(items[k], why)) back.push_back(items[k].orig);
        else if (failed.empty()) failed = mod_clean_name(items[k].orig.substr(items[k].orig.find_last_of(L'\\') + 1));
    }
    scan_installed(a);
    if (removable_page(a)) {
        const Grid g = grid_layout(a);
        int firstc = -1;
        for (int i = 0; i < item_count(a, g); ++i)
            if (std::find(back.begin(), back.end(), item_path(a, g, i)) != back.end()) {
                if (firstc < 0) firstc = i;
                if (back.size() > 1) a.inst_multi.push_back(item_path(a, g, i));
            }
        if (firstc >= 0) { a.inst_grid = true; a.inst_sel = firstc; ensure_cell_visible(a, g); }
    }
    a.sel_t0 = now_s();
    if (!failed.empty()) note(a, {T_I_UNDO_FAILED, {to_utf8(failed)}}, true);
    invalidate(a);
}

// ---- the red line of a mod whose files are gone: Reinstall (the file the player downloaded put back), Remove ----

int lost_find(const App& a, const std::string& archive_lc) {
    for (int i = 0; i < (int)a.reinstall.size(); ++i) if (a.reinstall[i].gone && a.reinstall[i].archive_lc == archive_lc) return i;
    return -1;
}

void lost_say(App& a, const Msg& m, bool error) {
    a.lost_note = m;
    a.lost_note_error = error;
    note(a, m, error);   // the Installed page's footer
}

// The chosen archive (the tool's file dialog, as Browse's)
std::wstring pick_archive(App& a) {
    std::wstring chosen;
    if (!a.hwnd) return chosen;
    IFileOpenDialog* d = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return chosen;
    DWORD o = 0;
    d->GetOptions(&o);
    d->SetOptions(o | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST);
    d->SetTitle(T(D_PICK_LOST).c_str());
    const std::wstring f_arc = filter_name(D_FILTER_ARCHIVES, "*.zip; *.7z; *.rar");
    COMDLG_FILTERSPEC spec[] = { { f_arc.c_str(), L"*.zip;*.7z;*.rar" }, { L"*.*", L"*.*" } };
    d->SetFileTypes(2, spec);
    if (SUCCEEDED(d->Show(a.hwnd))) {
        IShellItem* si = nullptr;
        if (SUCCEEDED(d->GetResult(&si)) && si) {
            PWSTR p = nullptr;
            if (SUCCEEDED(si->GetDisplayName(SIGDN_FILESYSPATH, &p)) && p) { chosen = p; CoTaskMemFree(p); }
            si->Release();
        }
    }
    d->Release();
    return chosen;
}

// The file goes where the emptied archive is and its record is written again (keep_pak.hpp); the paks are built with it at once
// (pak_build.hpp, as after any install), the Installed page reads its folders again
void lost_place(App& a, const std::string& archive_lc, const std::wstring& file) {
    const int i = lost_find(a, archive_lc);
    if (i < 0) return;
    const NeedsReinstall n = a.reinstall[i];
    const std::string name = keep_pak_lost_name(n);
    std::string why;
    if (!keep_pak_lost_place(a.game_dir, n.archive, file, why)) {
        lost_say(a, {T_LOST_FAILED, {name, why}}, true);
        return;
    }
    a.lost_done.push_back(n.archive_lc);
    a.lost_focus = -1;
    reload_reinstall(a);
    scan_installed(a);
    lost_say(a, {T_LOST_DONE, {name}}, false);
    if (a.hwnd && !a.game_dir.empty()) pak_build_request(a.hwnd, a.game_dir, "mods put in place");
    invalidate(a);
}

void lost_reinstall(App& a, int idx) {
    if (idx < 0 || idx >= (int)a.reinstall.size() || !a.reinstall[idx].gone || a.game_dir.empty() || a.installing || a.dlg.open) return;
    const NeedsReinstall n = a.reinstall[idx];
    const std::wstring file = pick_archive(a);
    if (file.empty()) return;
    std::string sha;
    const LostVerdict v = keep_pak_lost_check(a.game_dir, n.archive, file, &sha);
    if (sha.empty()) { lost_say(a, {T_LOST_FAILED, {keep_pak_lost_name(n), win_error(GetLastError())}}, true); return; }
    if (v == LostVerdict::Differs) {   // not the file the Manager installed: asked first (Yes goes on in lost_diff_yes)
        a.lost_pend = n.archive_lc;
        a.lost_pend_file = file;
        dlg_open(a, DLG_LOST_DIFF);
        return;
    }
    lost_place(a, n.archive_lc, file);
}

void lost_diff_yes(App& a) {
    const std::string arch = a.lost_pend;
    const std::wstring file = a.lost_pend_file;
    a.lost_pend.clear();
    a.lost_pend_file.clear();
    lost_place(a, arch, file);
}

// Remove: what the Installed page's remove does (mod_hold: out of the game's sight at once, the Undo bar, then the Recycle Bin and
// the paks built without it, finalize_removals); an archive no longer on the disk at all only loses its record
void lost_remove(App& a, int idx) {
    if (idx < 0 || idx >= (int)a.reinstall.size() || !a.reinstall[idx].gone || a.game_dir.empty() || a.installing || a.dlg.open) return;
    const NeedsReinstall n = a.reinstall[idx];
    const std::string name = keep_pak_lost_name(n);
    finalize_removals(a);   // an earlier removal still waiting for its Undo: final now
    std::wstring rel = L"reframework\\" + from_utf8(n.archive);
    for (auto& c : rel) if (c == L'/') c = L'\\';
    const std::wstring path = a.game_dir + L"\\" + rel;
    if (GetFileAttributesW(long_path_w(path).c_str()) == INVALID_FILE_ATTRIBUTES) {
        keep_pak_forget(a.game_dir, rel);
        if (a.hwnd) pak_build_request(a.hwnd, a.game_dir, "mods removed");
    } else {
        HeldMod h;
        std::string why;
        if (!mod_hold(a.game_dir, path, h, why)) { lost_say(a, {T_I_IN_USE, {name}}, true); return; }
        a.undo_items = {h};
        a.undo_names = {from_utf8(name)};
        if (a.hwnd) SetTimer(a.hwnd, 8, 8000, nullptr);   // the Undo bar stays 8 seconds, then the removal is final
    }
    a.lost_done.push_back(n.archive_lc);
    a.lost_focus = -1;
    reload_reinstall(a);
    scan_installed(a);
    lost_say(a, {T_I_REMOVED, {name}}, false);
    invalidate(a);
}

void lost_run(App& a, int line_btn) {   // a key's focus: 2 * line + button
    const std::vector<int> v = lost_idx(a);
    const int line = line_btn / 2;
    if (line < 0 || line >= (int)v.size()) return;
    if (line_btn % 2 == 0) lost_reinstall(a, v[line]); else lost_remove(a, v[line]);
}

void inst_toggle_multi(App& a, int i) {
    if (fluffy_page(a)) return;   // several are chosen to be removed: nothing here is
    const Grid g = grid_layout(a);
    if (i < 0 || i >= item_count(a, g)) return;
    if (a.inst_multi.empty() && a.inst_grid && a.inst_sel != i && a.inst_sel >= 0 && a.inst_sel < item_count(a, g) && !item_path(a, g, a.inst_sel).empty())
        a.inst_multi.push_back(item_path(a, g, a.inst_sel));   // the card the cursor was on is the first of the choice
    const std::wstring p = item_path(a, g, i);   // "": the default series, which stays
    const auto it = std::find(a.inst_multi.begin(), a.inst_multi.end(), p);
    if (it != a.inst_multi.end()) a.inst_multi.erase(it); else if (!p.empty()) a.inst_multi.push_back(p);
    a.inst_grid = true;
    a.inst_sel = i;
    a.sel_t0 = now_s();
    invalidate(a);
}

// Shift: every card from the cursor's to this one
void inst_range_multi(App& a, int i) {
    if (fluffy_page(a)) return;
    const Grid g = grid_layout(a);
    if (i < 0 || i >= item_count(a, g)) return;
    const int from = a.inst_grid ? std::max(0, std::min(a.inst_sel, item_count(a, g) - 1)) : i;
    a.inst_multi.clear();
    for (int k = std::min(from, i); k <= std::max(from, i); ++k) if (!item_path(a, g, k).empty()) a.inst_multi.push_back(item_path(a, g, k));
    a.inst_grid = true;
    a.inst_sel = from;
    a.sel_t0 = now_s();
    invalidate(a);
}

float text_width_of(const std::wstring& str, IDWriteTextFormat* f) {
    IDWriteTextLayout* l = nullptr;
    g_dw->CreateTextLayout(str.c_str(), (UINT32)str.size(), f, 10000.f, 100.f, &l);
    if (!l) return 0.f;
    DWRITE_TEXT_METRICS m{};
    l->GetMetrics(&m);
    l->Release();
    return m.widthIncludingTrailingWhitespace;
}

// The menu on a card, drawn by the Manager in its own style (Apple's order: what is harmless first, the destructive row last, in red,
// after a separator). Opens at (x, y), flipped left / up near the window's edges.
void ctx_close(App& a) {
    if (!a.ctx.open) return;
    a.ctx.open = false;
    a.ctx.rows.clear();
    invalidate(a);
}

void ctx_open(App& a, int cell, float x, float y) {
    ctx_close(a);
    if (cell < 0 || a.page != 1 || a.game_dir.empty()) return;
    const Grid g = grid_layout(a);
    if (cell >= item_count(a, g)) return;
    if (!in_multi(a, item_path(a, g, cell))) {
        a.inst_multi.clear();
        a.inst_grid = true;
        a.inst_sel = cell;
        a.sel_t0 = now_s();
    }
    const size_t n = removal_cells(a, cell).size();
    const bool several = n > 1;
    std::vector<App::CtxRow> rows;
    if (!several) rows.push_back({2, T(T_I_SHOW), 0, false, false, {}});
    if (!several && nsfw_movable(a)) {
        const bool to = a.inst[a.cat].dir == L"costume_mods";
        rows.push_back({3, T(to ? T_H_MARK_NSFW : T_H_UNMARK_NSFW), to ? 1 : 2, false, false, {}});
    }
    if (!several) {   // the outfit row under the cursor: Hide / Show in the game
        const int oi = out_index(a);
        if (oi >= 0 && !(a.fluffy_only && fluffy_page(a))) rows.push_back({4, T(a.show[oi].shown ? T_H_HIDE : T_H_SHOW), a.show[oi].shown ? 2 : 1, false, false, {}});
    }
    if (n > 0) rows.push_back({1, several ? T(T_I_DELETE_N, {std::to_string(n)}) : T(T_I_DELETE), 3, true, !rows.empty(), {}});   // the default series stays: no Delete
    const float rh = 38.f, sepv = 11.f, pad = 6.f, iconw = 34.f;
    float tw = 0;
    for (auto& r : rows) tw = std::max(tw, text_width_of(r.label, g_f.footer));
    const float w = std::max(210.f, tw + iconw + 26.f + 2 * pad);
    float hgt = 2 * pad, yy = pad;
    for (auto& r : rows) { if (r.sep) { hgt += sepv; yy += sepv; } r.r = D2D1::RectF(pad, yy, w - pad, yy + rh); hgt += rh; yy += rh; }
    float px = x, py = y;
    if (px + w > a.W - 8.f) px = x - w;   // near the right edge: it opens to the left of the cursor
    if (py + hgt > a.H - 8.f) py = y - hgt;   // near the bottom: upward
    px = std::max(8.f, std::min(px, a.W - w - 8.f));
    py = std::max(8.f, std::min(py, a.H - hgt - 8.f));
    a.ctx.rows = rows;
    a.ctx.open = true;
    a.ctx.cell = cell;
    a.ctx.sel = -1;
    a.ctx.x = px; a.ctx.y = py; a.ctx.w = w; a.ctx.h = hgt;
    a.ctx.t0 = now_s();
    invalidate(a);
}

int ctx_row_at(const App& a, float x, float y) {
    if (!a.ctx.open) return -1;
    for (int i = 0; i < (int)a.ctx.rows.size(); ++i) {
        const D2D1_RECT_F& r = a.ctx.rows[i].r;
        if (x >= a.ctx.x + r.left && x < a.ctx.x + r.right && y >= a.ctx.y + r.top && y < a.ctx.y + r.bottom) return i;
    }
    return -1;
}

void ctx_run(App& a, int row) {
    if (!a.ctx.open || row < 0 || row >= (int)a.ctx.rows.size()) return;
    const int id = a.ctx.rows[row].id, cell = a.ctx.cell;
    ctx_close(a);
    const Grid g = grid_layout(a);
    if (cell < 0 || cell >= item_count(a, g)) return;
    if (id == 1) remove_cells(a, removal_cells(a, cell));
    else if (id == 2) {
        const std::wstring p = item_path(a, g, cell);
        if (p.empty()) {   // the default series is music_mods itself
            const std::wstring root = a.game_dir + L"\\" + kMusicDir;
            ShellExecuteW(a.hwnd, L"open", root.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            return;
        }
        const std::wstring arg = L"/select,\"" + p + L"\"";
        ShellExecuteW(a.hwnd, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL);
    } else if (id == 3) move_nsfw_selected(a);
    else if (id == 4) show_toggle(a, cell, -1);
}

// Menu key / Shift+F10: the menu on the card the cursor is on
void ctx_open_at_cursor(App& a) {
    if (!(removable_page(a) || fluffy_page(a)) || !a.inst_grid) return;
    const Grid g = grid_layout(a);
    if (a.inst_sel < 0 || a.inst_sel >= item_count(a, g)) return;
    const InstPanel ip = inst_panel(a);
    const D2D1_RECT_F r = item_rect(a, g, a.inst_sel);
    ctx_open(a, a.inst_sel, r.left + 44.f, ip.y0 - a.panel_scroll + r.top + std::min(44.f, (r.bottom - r.top) / 2));
}

// ---- Music: the series of the Installed tab, a series' name typed in the footer, the crop tool of its logo ----

void ensure_music_visible(App& a) {
    const auto v = music_rows(a);
    if (a.inst_sel < 0 || a.inst_sel >= (int)v.size()) return;
    const InstPanel p = inst_panel(a);
    const MRow& r = v[a.inst_sel];
    const float view = p.bottom - p.y0;
    float bottom = r.y + r.h + 10.f;
    if (r.t < 0 && a.music[r.s].tracks.empty()) bottom += kEmptyH;   // its "no track" line with it
    if (bottom > a.panel_scroll + view) a.panel_scroll = bottom - view;
    if (r.y - 4.f < a.panel_scroll) a.panel_scroll = std::max(0.f, r.y - 4.f);
}

// The cursor on the row of a series (s), or of a file of it (file), after the rows changed
void music_select(App& a, const std::wstring& folder, const std::wstring& file) {
    const auto v = music_rows(a);
    for (int i = 0; i < (int)v.size(); ++i) {
        const MusicSeries& s = a.music[v[i].s];
        if (_wcsicmp(s.folder.c_str(), folder.c_str()) != 0) continue;
        if (file.empty() ? v[i].t < 0 : (v[i].t >= 0 && _wcsicmp(s.tracks[v[i].t].file.c_str(), file.c_str()) == 0)) {
            a.inst_grid = true;
            a.inst_sel = i;
            a.sel_t0 = now_s();
            ensure_music_visible(a);
            return;
        }
    }
}

std::string series_name(const std::wstring& folder) { return folder.empty() ? std::string(kDefaultSeries) : to_utf8(folder); }

void note(App& a, const Msg& m, bool error) { a.inst_note = m; a.inst_note_error = error; invalidate(a); }

// Left / right on a track: into the previous / next series (its file renamed into that folder); music mods stay in the default one
void music_shift(App& a, int row, int dir) {
    const auto v = music_rows(a);
    if (row < 0 || row >= (int)v.size() || v[row].t < 0) return;
    const MusicSeries& s = a.music[v[row].s];
    const MusicTrack t = s.tracks[v[row].t];
    a.inst_grid = true;
    a.inst_sel = row;
    if (t.mod || a.music.size() < 2) { invalidate(a); return; }
    const int n = (int)a.music.size();
    const std::wstring from = s.folder, to = a.music[((v[row].s + (dir < 0 ? -1 : 1)) % n + n) % n].folder;
    const MoveResult r = music_move_track(a.game_dir, from, t.file, to);
    if (r.ok) {
        scan_installed(a);
        music_select(a, to, t.file);
        note(a, {T_NOTE_TRACK_MOVED, {series_name(to)}}, false);   // a new number there, the old one an alias
    } else {
        note(a, r.error, true);
    }
}

// A series' name, typed in the footer (Enter confirms, Esc cancels)
void begin_edit(App& a, int kind, const std::wstring& from) {
    if (a.game_dir.empty() || a.crop.on) return;
    a.edit = kind;
    a.edit_from = from;
    a.edit_text = kind == 2 ? from : std::wstring();
    a.edit_t0 = now_s();
    a.inst_note = Msg();
    invalidate(a);
}

void commit_edit(App& a) {
    if (!a.edit) return;
    std::wstring name = a.edit_text;
    while (!name.empty() && name.back() == L' ') name.pop_back();
    while (!name.empty() && name[0] == L' ') name.erase(0, 1);
    const int kind = a.edit;
    if (name.empty() || (kind == 2 && name == a.edit_from)) { a.edit = 0; invalidate(a); return; }
    const MoveResult r = kind == 1 ? music_new_series(a.game_dir, name) : music_rename_series(a.game_dir, a.edit_from, name);
    if (!r.ok) { note(a, r.error, true); return; }   // the name stays, to be changed
    a.edit = 0;
    if (kind == 2)   // the tracks waiting for it follow it
        for (auto& it : a.items) if (_wcsicmp(it.series.c_str(), a.edit_from.c_str()) == 0) { it.series = name; apply_series(it); }
    if (kind == 1 && a.page == 0 && a.sel < (int)a.items.size()) {   // made from a track of the list: that track goes there
        Item& it = a.items[a.sel];
        if (!it.reading && it.c.music == Classification::Track && it.done != Item::Installed) { it.series = name; apply_series(it); }
    }
    refresh_exists(a);
    if (a.page == 1) {
        scan_installed(a);
        music_select(a, name, L"");
    }
    note(a, kind == 1 ? Msg{T_NOTE_SERIES_MADE, {to_utf8(name)}} : Msg{T_NOTE_SERIES_RENAMED, {to_utf8(name)}}, false);
}

// A file dialog of the tool (the one Browse uses), for pictures or music files
std::vector<std::wstring> pick_files(App& a, TextId title, bool pictures, bool multi) {
    std::vector<std::wstring> paths;
    if (!a.hwnd) return paths;
    IFileOpenDialog* d = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return paths;
    DWORD o = 0;
    d->GetOptions(&o);
    d->SetOptions(o | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | (multi ? FOS_ALLOWMULTISELECT : 0));
    d->SetTitle(T(title).c_str());
    const std::wstring f_pic = filter_name(D_FILTER_PICTURES, "*.png; *.jpg; *.jpeg; *.bmp; *.gif; *.webp");
    const std::wstring f_mus = filter_name(D_FILTER_MUSIC, "*.mp3; *.ogg; *.wav; *.flac");
    COMDLG_FILTERSPEC pic[] = { { f_pic.c_str(), L"*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.webp" }, { L"*.*", L"*.*" } };
    COMDLG_FILTERSPEC mus[] = { { f_mus.c_str(), L"*.mp3;*.ogg;*.wav;*.flac" }, { L"*.*", L"*.*" } };
    d->SetFileTypes(2, pictures ? pic : mus);
    if (SUCCEEDED(d->Show(a.hwnd))) {
        IShellItemArray* arr = nullptr;
        if (SUCCEEDED(d->GetResults(&arr)) && arr) {
            DWORD n = 0;
            arr->GetCount(&n);
            for (DWORD i = 0; i < n; ++i) {
                IShellItem* si = nullptr;
                if (FAILED(arr->GetItemAt(i, &si))) continue;
                PWSTR p = nullptr;
                if (SUCCEEDED(si->GetDisplayName(SIGDN_FILESYSPATH, &p)) && p) { paths.push_back(p); CoTaskMemFree(p); }
                si->Release();
            }
            arr->Release();
        }
    }
    d->Release();
    return paths;
}

// B on a series: music files for it, into the To install list (copied from there, Skip / Replace as any mod)
void add_tracks(App& a) {
    if (!is_music(a)) return;
    const MusicSeries* s = music_series_at(a);
    const std::wstring folder = s ? s->folder : std::wstring();
    const std::vector<std::wstring> paths = pick_files(a, D_ADD_TRACKS, false, true);
    if (paths.empty()) return;
    add_paths(a, paths, folder);
    set_page(a, 0);
}

// ---- the crop tool ----
void crop_clamp(App::Crop& c) {
    const double w = c.img.full_w, h = c.img.full_h, most = std::min(w, h);
    c.side = std::max(std::min(most, std::max(16.0, most / 40.0)), std::min(c.side, most));
    c.cx = std::max(c.side / 2, std::min(w - c.side / 2, c.cx));
    c.cy = std::max(c.side / 2, std::min(h - c.side / 2, c.cy));
}
void crop_centre(App::Crop& c) {   // the loader's own cut: the centre square
    c.side = std::min(c.img.full_w, c.img.full_h);
    c.cx = c.img.full_w / 2.0;
    c.cy = c.img.full_h / 2.0;
}
bool crop_load(App& a, const std::wstring& path, const CoverSource* zone) {
    DecodedImage img;
    if (!image_decode(path, 2048, img)) { note(a, {T_NOTE_IMAGE_UNREADABLE, {}}, true); return false; }
    release(a.crop.bmp);
    a.crop.owner = nullptr;
    a.crop.img = std::move(img);
    a.crop.src = path;
    crop_centre(a.crop);
    if (zone && zone->have_zone && zone->side > 0 && zone->side <= std::min(a.crop.img.full_w, a.crop.img.full_h)) {
        a.crop.side = zone->side;
        a.crop.cx = zone->x + zone->side / 2.0;
        a.crop.cy = zone->y + zone->side / 2.0;
    }
    crop_clamp(a.crop);
    invalidate(a);
    return true;
}
// I on a series: the crop tool with its picture (the original kept by the last crop, else the loader's logo), else one chosen
void open_crop(App& a, const std::wstring& folder) {
    if (folder.empty() || a.game_dir.empty()) return;
    const std::wstring dir = a.game_dir + L"\\" + kMusicDir + L"\\" + folder;
    const CoverSource cs = music_cover_source(dir);
    std::wstring path = cs.path;
    if (path.empty()) {
        const auto p = pick_files(a, D_PICK_IMAGE, true, false);
        if (p.empty()) return;
        path = p[0];
    }
    if (!crop_load(a, path, path == cs.path ? &cs : nullptr)) return;
    a.crop.on = true;
    a.crop.series = folder;
    a.crop.drag = false;
    a.edit = 0;
    a.sel_t0 = now_s();
    invalidate(a);
}
void close_crop(App& a) {
    if (a.crop.drag && a.hwnd) ReleaseCapture();
    release(a.crop.bmp);
    a.crop = App::Crop();
    invalidate(a);
}
void crop_other(App& a) {
    const auto p = pick_files(a, D_PICK_IMAGE, true, false);
    if (!p.empty()) crop_load(a, p[0], nullptr);
}
void crop_save(App& a) {
    App::Crop& c = a.crop;
    if (!c.on) return;
    const int side = (int)std::lround(c.side);
    const int x = (int)std::lround(c.cx - c.side / 2), y = (int)std::lround(c.cy - c.side / 2);
    const std::wstring folder = c.series;
    const CoverSaved r = music_cover_save(c.src, x, y, side, a.game_dir + L"\\" + kMusicDir + L"\\" + folder);
    if (!r.ok) { note(a, {T_NOTE_COVER_FAILED, {cause(r.error)}}, true); return; }
    close_crop(a);
    scan_installed(a);
    music_select(a, folder, L"");
    note(a, {T_NOTE_COVER_SAVED, {std::to_string(r.side)}}, false);
}
void crop_move(App& a, double dx, double dy) {   // by a part of the square's side
    a.crop.cx += dx * a.crop.side;
    a.crop.cy += dy * a.crop.side;
    crop_clamp(a.crop);
    invalidate(a);
}
void crop_zoom(App& a, double f) {   // f < 1: a smaller square (closer in)
    a.crop.side *= f;
    crop_clamp(a.crop);
    invalidate(a);
}

// ---- the crash report (Options) ----
void make_crash_report(App& a) {
    if (a.crash_busy || a.game_dir.empty()) return;
    a.crash = crash_look(a.game_dir);
    a.crash_note = Msg();
    if (!a.crash.has_log && !a.crash.has_dump) { a.crash_note = {T_CR_NOTHING, {}}; a.crash_note_error = true; invalidate(a); return; }
    const HWND h = a.hwnd;
    if (!h) return;
    a.crash_busy = true;
    const std::wstring game = a.game_dir;
    const bool dump = a.crash_dump;
    const std::wstring out = a.opt.report_out;   // tests: a folder of theirs, else the Desktop
    std::thread([h, game, dump, out] {
        const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));   // DXGI, the shell's folder
        auto* r = new CrashReport(crash_make(game, dump, out));
        if (com) CoUninitialize();
        if (!PostMessageW(h, MSG_CRASH, 0, (LPARAM)r)) delete r;
    }).detach();
    invalidate(a);
}
void send_crash_report(App& a);
void crash_done(App& a, CrashReport& r) {
    a.crash_busy = false;
    a.crash_note_error = !r.ok;
    if (r.ok) {
        a.crash_last = r;
        a.sent_tried = false;   // a new report: not sent yet
        a.send_last = CrashSent();
        a.crash_note = {T_NOTE_CRASH_MADE, {to_utf8(r.zip.substr(r.zip.find_last_of(L'\\') + 1)), std::to_string((r.zip_size + 1023) / 1024)}};
        if (a.hwnd && a.opt.report_out.empty()) {
            const std::wstring arg = L"/select,\"" + r.zip + L"\"";
            ShellExecuteW(a.hwnd, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL);
        }
    } else {
        a.crash_note = r.error;
    }
    if (r.ok && a.opt.send_after) send_crash_report(a);   // tests: --send
    invalidate(a);
}
// S on the Crash report tab: the report made last, to the mods' server (never by itself)
void send_crash_report(App& a) {
    if (!a.hwnd || a.send_busy || a.crash_busy || !a.crash_last.ok || a.crash_last.steam_exit) return;
    const CrashSignin s = crash_signin(a.game_dir);
    a.crash_signed = s.ok;
    a.sent_tried = true;
    if (!s.ok) {   // nothing to send with: said, the zip stays
        a.send_last = CrashSent();
        a.send_last.why = {T_CR_WHY_SIGNIN, {}};
        a.crash_note = {T_CR_NOT_SENT, {cause_arg(a.send_last.why)}};
        a.crash_note_error = true;
        invalidate(a);
        return;
    }
    a.send_busy = true;
    a.crash_note = Msg();
    const HWND h = a.hwnd;
    std::thread([h, rep = a.crash_last, s] {
        auto* r = new CrashSent(crash_send(rep, s));
        if (!PostMessageW(h, MSG_SENT, 0, (LPARAM)r)) delete r;
    }).detach();
    invalidate(a);
}
void sent_done(App& a, const CrashSent& r) {
    a.send_busy = false;
    a.send_last = r;
    a.crash_note_error = !r.ok;
    const std::string kb = std::to_string((r.bytes + 1023) / 1024);
    a.crash_note = r.ok ? Msg{r.replaced ? T_CR_SENT_REPLACED : T_CR_SENT, {kb}} : Msg{T_CR_NOT_SENT, {cause_arg(r.why)}};
    invalidate(a);
}

void show_crash_zip(App& a) {
    if (!a.hwnd || !a.crash_last.ok || !file_exists_w(a.crash_last.zip)) return;
    const std::wstring arg = L"/select,\"" + a.crash_last.zip + L"\"";
    ShellExecuteW(a.hwnd, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL);
}

// ---- the game: running or not, started through Steam ----

// True when the state changed. --running forces it (the tests' pictures).
bool check_game(App& a, bool force = false) {
    const double t = now_s();
    if (!force && t - a.game_checked < 2.0) return false;
    a.game_checked = t;
    const bool r = a.opt.running >= 0 ? a.opt.running == 1 : game_process_running();
    if (r == a.game_running) return false;
    a.game_running = r;
    if (r) a.launch_t0 = -100;
    return true;
}

// Steam was asked a moment ago and the game is not there yet
bool game_starting(const App& a) { return a.opt.running == 2 || (!a.game_running && now_s() - a.launch_t0 < 20.0); }

void launch_game(App& a) {
    if (!a.hwnd || a.game_running || game_starting(a) || a.up_busy == 2 || a.un_busy) return;
    const HINSTANCE r = ShellExecuteW(a.hwnd, L"open", L"steam://rungameid/1364780", nullptr, nullptr, SW_SHOWNORMAL);
    a.launch_failed = reinterpret_cast<INT_PTR>(r) <= 32;
    if (!a.launch_failed) a.launch_t0 = now_s();
    invalidate(a);
}

// ---- SF6 OVERDRIVE EDITION's own updates (suite_update.hpp) ----

// asked: F on the Options page's row (looked up even when the automatic check is turned off in the game's state.json).
// keep_notes: after an install, what it said stays said.
void queue_update_check(App& a, bool asked, bool keep_notes, const std::string& tag) {
    if (!a.updater || a.up_busy) return;
    if (!keep_notes) {
        a.up_note = Msg();
        a.up_fail.clear();
    }
    if (a.game_dir.empty()) a.up_check = SuiteCheck();   // no game folder: the sorter's own version is still looked up
    UpdateJob j;
    j.gen = a.gen;
    j.game_dir = a.game_dir;
    j.manifest = a.opt.manifest;
    j.asked = asked;
    j.tag = tag;
    a.up_busy = 1;
    a.updater->push(std::move(j));
    invalidate(a);
}

// What F does on the suite's row: the install when a release waits and nothing forbids it (the game running, mods being copied)
bool update_installable(const App& a) {
    return a.up_check.state == SuiteCheck::Available && a.up_check.plan && !a.game_running && !a.installing;
}
// On the sorter's own row: the game may run (the exe is the only file replaced), mods must not be on their way (it starts again)
bool self_installable(const App& a) {
    return a.self_check.state == SelfCheck::Available && a.self_check.plan && !a.installing;
}

// The two update rows are choices (suite_update.hpp, set_suite_auto / set_self_auto: each row its own switch). The suite's only
// where the suite is installed: its switch is the game folder's state.json.
bool suite_switchable(const App& a) { return !a.game_dir.empty() && a.up_check.installed > 0; }
// A row says Off when its switch is off, unless a look-up the player asked for (More, the Home, the tray) found an update: then it
// offers it as when on, and F installs it
bool suite_shows_off(const App& a) { return suite_switchable(a) && !a.up_check.auto_on && a.up_check.state != SuiteCheck::Available; }
bool self_shows_off(const App& a) { return !a.self_check.auto_on && a.self_check.state != SelfCheck::Available; }

// < >, a click on the value, F on a row turned off: its switch written at once, then everything looked up again as at start (a row
// turned on says what it finds, a row turned off says Off). Not while a look-up or an install runs: what it brings back would be
// the old switch's.
void toggle_auto(App& a, int row) {
    if (!a.updater || a.up_busy || a.un_busy) return;
    if (row == OPT_SUITE) {
        if (!suite_switchable(a)) return;
        const bool on = !a.up_check.auto_on;
        if (!set_suite_auto(a.game_dir, on)) {   // state.json not written: nothing changed, the row says what is true
            suite_log(a.game_dir, std::string("Options: the automatic look-up could not be turned ") + (on ? "on" : "off") + " (state.json not written)");
            return;
        }
        a.up_check.auto_on = on;
    } else if (row == OPT_SELF) {
        const bool on = !a.self_check.auto_on;
        set_self_auto(on);
        a.self_check.auto_on = on;
    } else {
        return;
    }
    queue_update_check(a, false);
}

void update_action(App& a) {
    if (a.un_busy) return;   // nothing else while the suite is being taken out
    if (a.opt_sel == OPT_STARTUP) { set_startup(a, !a.startup_on); return; }
    if (a.opt_sel == OPT_KEEPPAK) { a.keep_pak = !a.keep_pak; keep_pak_set(a.keep_pak); return; }
    if (a.opt_sel == OPT_KEEPEXIST) { keep_existing(a); return; }
    if (a.opt_sel == OPT_REMOVE) { remove_from_pc(a); return; }
    if (a.opt_sel >= OPT_SUPPORT) {   // a support link: opened in the default browser
        if (const SupportLink* l = support_link(a.opt_sel - OPT_SUPPORT)) ShellExecuteW(a.hwnd, L"open", l->url, nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }
    // an update row turned off: F turns it on (then it looks up), as F changes this page's other choices
    if ((a.opt_sel == OPT_SELF && self_shows_off(a)) || (a.opt_sel == OPT_SUITE && suite_shows_off(a))) {
        toggle_auto(a, a.opt_sel);
        return;
    }
    if (!a.updater || a.up_busy || a.opt_sel == OPT_LANG) return;
    const bool self = a.opt_sel == OPT_SELF;
    if (!self && a.game_dir.empty()) return;
    if (self ? !self_installable(a) : !update_installable(a)) { queue_update_check(a, true); return; }
    a.up_note = Msg();
    a.up_fail.clear();
    a.up_progress.reset();
    UpdateJob j;
    j.kind = self ? 2 : 1;
    j.gen = a.gen;
    j.game_dir = a.game_dir;
    j.check = a.up_check;
    j.self = a.self_check;
    j.lang = language();
    j.running = a.game_running;
    j.progress = &a.up_progress;
    j.assets = a.opt.assets;
    a.up_self = self;
    a.up_busy = 2;
    a.updater->push(std::move(j));
    invalidate(a);
}

// The Home's "installed" screen (its release, what it left out, the Manager on this PC) holds while it is still true: an update
// to offer, the suite gone, or another release installed since (the Options row, the game's box) send the Home back to what the
// look-up says (03/12: a window open since the first install still said 1.59.1 after 1.60.0 and 1.61.0 went in)
void home_done_check(App& a) {
    if (!a.home_done) return;
    const SuiteCheck& c = a.up_check;
    if (c.state == SuiteCheck::Available || c.state == SuiteCheck::NotInstalled || (c.state == SuiteCheck::Current && c.latest != a.home_version) ||
        (a.home_left.empty() && !suite_missing(c).empty())) {   // a mod gone right after the install (an antivirus)
        a.home_done = false;
        a.home_left.clear();
    }
}

void push_kick(App& a);
void set_page(App& a, int page);
void select_option(App& a, int row);

// The answer to "Check for updates" (More): said in plain words, or the Home / the Options page shows what it found
void check_answered(App& a) {
    a.check_asked = false;
    const SuiteCheck& c = a.up_check;
    if (c.state == SuiteCheck::Available || c.state == SuiteCheck::NotInstalled || !suite_missing(c).empty()) { set_page(a, 4); return; }
    if (a.self_check.state == SelfCheck::Available) { set_page(a, 2); select_option(a, OPT_SELF); return; }
    if (c.state == SuiteCheck::Failed || a.self_check.state == SelfCheck::Failed) { a.more_msg = Msg{T_HOME_FAILED, {}}; a.more_err = true; return; }
    if (c.state == SuiteCheck::NoGame) { a.more_msg = Msg{T_HOME_GAME_MISSING, {}}; a.more_err = true; return; }
    a.more_msg = Msg{T_CHECK_UPTODATE, {}};
    a.more_err = false;
}

void home_install(App& a, bool choice, int ref = 0);

// The Home's install found a REFramework of the player's that is not the release's: Replace or Keep, which is newer said under the
// question (the focus on Keep when theirs is newer or that cannot be told); the answer starts the install again
void ref_ask_dialog(App& a, const RefCompare& c) {
    const std::string theirs = c.theirs.empty() ? "?" : c.theirs, ours = c.ours.empty() ? "?" : c.ours;
    std::wstring more = c.order == RefCompare::TheirsNewer ? T(T_REF_THEIRS_NEWER, {theirs, ours})
                      : c.order == RefCompare::TheirsOlder ? T(T_REF_THEIRS_OLDER, {theirs, ours}) : T(T_REF_UNKNOWN);
    more += L" " + T(T_REF_BACKUP);
    dlg_ask(a, T(T_REF_Q), more, {T(T_B_REPLACE), T(T_B_KEEP)}, c.order == RefCompare::TheirsOlder ? 0 : 1, [](App& a, int b) {
        suite_log(a.game_dir, std::string("REFramework already there: the player said ") + (b == 0 ? "Replace" : "Keep"));
        home_install(a, true, b == 0 ? 1 : 2);
    });
}

void apply_update(App& a, UpdateResult& r) {
    a.up_busy = 0;
    if (r.kind == 0) {
        if (!r.tag.empty() && (r.check.state == SuiteCheck::Failed || r.self.state == SelfCheck::Failed)) {
            // the announced release's manifest is not there yet (GitHub is still publishing): again in 2 minutes, 5 times
            suite_log(a.game_dir, "push: the manifest of " + r.tag + " is not readable yet (" + r.check.why + ")");
            if (++a.push_tries <= 5 && a.hwnd) SetTimer(a.hwnd, 7, (UINT)std::max(1.0, 2 * 60 * 1000 / push_time_scale()), nullptr);
            else { a.push_tag.clear(); suite_log(a.game_dir, "push: given up on " + r.tag); }
            if (a.check_asked) check_answered(a);
            return;
        }
        if (!r.tag.empty()) { suite_log(a.game_dir, "push: " + r.tag + " confirmed by its manifest: " + std::to_string((int)r.check.state)); a.push_tag.clear(); }
        a.up_check = std::move(r.check);
        a.self_check = std::move(r.self);
        home_done_check(a);
        notify_updates(a);
        if (a.check_asked) check_answered(a);
        push_kick(a);
        return;
    }
    const bool home = r.kind == 1 && a.up_home;
    a.up_home = false;
    if (r.kind == 1 && r.ref_ask) { ref_ask_dialog(a, r.ref_cmp); return; }   // nothing installed yet: the player's word first
    const bool ok = r.kind == 2 ? r.sinst.ok : r.inst.ok;
    if (!ok) {
        a.up_fail = r.kind == 2 ? r.sinst.message : r.inst.message;   // it stays offered: F tries again
        a.up_fail_kind = r.kind == 2 ? r.sinst.fail : r.inst.fail;
        a.up_fail_what = r.kind == 2 ? r.sinst.what : r.inst.what;
    } else if (r.kind == 2) {
        a.self_check.state = SelfCheck::Current;   // the exe on disk; this window is still the old one: it hands over (MSG_UPDATE)
        a.self_check.current = r.sinst.version;
        a.self_check.plan.reset();
        a.up_note = Msg{T_NOTE_SELF_UPDATED, {r.sinst.version}};
        a.self_restart = true;
    } else {
        a.up_check.state = SuiteCheck::Current;
        a.up_check.latest = r.inst.version;
        a.up_check.lines.clear();
        a.up_check.plan.reset();
        a.up_check.ignored = false;
        a.up_note = Msg{T_NOTE_UPDATED, {r.inst.version}};
        a.kept_zip = has_kept_zip(a);
        home_done_check(a);
        if (home) {   // the Home says it is installed, and its button starts the game
            a.home_done = true;
            // INSTALL EVERYTHING: the Manager onto this PC too (its copy, its shortcuts), Start with Windows checked. Never from
            // a screenshot (no window: the box is only drawn checked)
            if (a.hwnd) {
                std::string why;
                a.home_on_pc = pc_install(&why);
                if (!a.home_on_pc) suite_log(a.game_dir, "the Manager was not copied to this PC: " + why);
                else if (!pc_set_startup(true, &why)) suite_log(a.game_dir, "Start with Windows not set: " + why);
                a.startup_on = pc_startup_on();
            } else {
                a.home_on_pc = a.startup_on = true;
            }
            a.home_version = r.inst.version;
            a.home_list = false;
            a.home_on.clear();
            a.home_left.clear();
            for (auto& l : r.inst.left_out) {
                const std::string id = l.substr(0, l.find_first_of(" :"));
                std::string name = id == kBaseId ? (a.up_check.has_base && !a.up_check.base.name.empty() ? a.up_check.base.name : "REFramework") : id;
                for (auto& p : a.up_check.packages) if (p.id == id) name = p.name;
                if (std::find(a.home_left.begin(), a.home_left.end(), name) == a.home_left.end()) a.home_left.push_back(name);
            }
        }
        if (a.worker && !a.game_dir.empty()) {   // the Slots Loader may be there now: its folders read again (the header's line)
            Job j;
            j.type = Job::Init;
            j.gen = a.gen;
            j.game_dir = a.game_dir;
            a.worker->push(j);
        }
        queue_update_check(a, false, true);   // what the game folder holds now (the Home's list, the Options rows)
        // ---- pak_build.hpp: the Slots Loader's paks built now, not at the game's next start ----
        if (a.hwnd && !a.game_dir.empty()) pak_build_request(a.hwnd, a.game_dir, home ? "suite installed" : "suite updated");
    }
}

// ---- the server push (update_push.hpp): a version announced; confirmed by that release's own manifest, then the Home shows it ----

void on_pushed_version(App& a, const std::string& v) {
    if (!push_version_ok(v) || a.game_dir.empty()) return;
    const SuiteCheck& c = a.up_check;
    const bool known = (c.state == SuiteCheck::Current || c.state == SuiteCheck::Available || c.state == SuiteCheck::NotInstalled) &&
                       !c.latest.empty() && !sf6up::newer(v, c.latest);
    if (known || (a.push_tag == v)) return;   // nothing newer than what the Home already knows, or being confirmed
    a.push_tag = v;
    a.push_tries = 0;
    push_kick(a);
}

// Starts the look-up for the announced version when nothing else is on the network (again after each look-up and install)
void push_kick(App& a) {
    if (a.push_tag.empty() || a.up_busy || !a.updater || a.game_dir.empty()) return;
    suite_log(a.game_dir, "push: reading the manifest of " + a.push_tag);
    queue_update_check(a, false, true, a.push_tag);
}

// ---- this PC: the icon near the clock, Start with Windows, Remove from this PC (this_pc.hpp) ----

// The Manager's icon (res\manager.rc: icon 1) at a system size for a DPI: SM_CXICON (the window, Alt+Tab), SM_CXSMICON (the title
// bar, the icon near the clock). Loaded once per size and DPI, kept (shared by the window and the tray)
HICON app_icon(int metric, UINT dpi) {
    static std::map<std::pair<int, UINT>, HICON> cache;
    auto& h = cache[{metric, dpi}];
    if (!h) {
        const int px = GetSystemMetricsForDpi(metric, dpi ? dpi : 96);
        h = (HICON)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, px, px, LR_DEFAULTCOLOR);
        if (!h) h = LoadIconW(nullptr, MAKEINTRESOURCEW(32512));
    }
    return h;
}

// The window's two icons at its DPI (at start, on a move to another screen)
void set_window_icons(App& a) {
    if (!a.hwnd) return;
    const UINT dpi = GetDpiForWindow(a.hwnd);
    SendMessageW(a.hwnd, WM_SETICON, ICON_BIG, (LPARAM)app_icon(SM_CXICON, dpi));
    SendMessageW(a.hwnd, WM_SETICON, ICON_SMALL, (LPARAM)app_icon(SM_CXSMICON, dpi));
}

void tray_add(App& a) {
    if (!a.hwnd) return;
    NOTIFYICONDATAW n{sizeof n};
    n.hWnd = a.hwnd;
    n.uID = 1;
    n.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    n.uCallbackMessage = MSG_TRAY;
    n.hIcon = app_icon(SM_CXSMICON, GetDpiForWindow(a.hwnd));   // the Manager's own, at the small size of the window's DPI
    wcsncpy_s(n.szTip, T(T_TITLE).c_str(), _TRUNCATE);
    if (a.tray) { a.tray = Shell_NotifyIconW(NIM_MODIFY, &n) != FALSE; return; }   // another DPI: its icon again
    a.tray = Shell_NotifyIconW(NIM_ADD, &n) != FALSE;
    n.uVersion = NOTIFYICON_VERSION_4;
    if (a.tray) Shell_NotifyIconW(NIM_SETVERSION, &n);
}

void tray_remove(App& a) {
    if (!a.tray) return;
    NOTIFYICONDATAW n{sizeof n};
    n.hWnd = a.hwnd;
    n.uID = 1;
    Shell_NotifyIconW(NIM_DELETE, &n);
    a.tray = false;
}

// A Windows notification from the icon (kind: what a click on it opens: 1 the Home's update, 2 the Manager's row, 0 nothing)
void tray_balloon(App& a, const std::wstring& text, int kind) {
    if (!a.tray) return;
    wchar_t nb[4];
    if (GetEnvironmentVariableW(L"SF6_MANAGER_NO_BALLOON", nb, 4)) return;   // tests: no notification on the desktop (the log line is written all the same)
    NOTIFYICONDATAW n{sizeof n};
    n.hWnd = a.hwnd;
    n.uID = 1;
    n.uFlags = NIF_INFO;
    n.dwInfoFlags = NIIF_INFO | NIIF_RESPECT_QUIET_TIME;
    wcsncpy_s(n.szInfoTitle, T(T_TITLE).c_str(), _TRUNCATE);
    wcsncpy_s(n.szInfo, text.c_str(), _TRUNCATE);
    a.balloon = kind;
    Shell_NotifyIconW(NIM_MODIFY, &n);
}

// The window out of the tray (or of the taskbar), in front
void show_window(App& a) {
    if (!a.hwnd) return;
    const bool hidden = !IsWindowVisible(a.hwnd);
    ShowWindow(a.hwnd, IsIconic(a.hwnd) ? SW_RESTORE : SW_SHOW);
    SetForegroundWindow(a.hwnd);
    if (hidden) SetTimer(a.hwnd, 1, 33, nullptr);   // its drawing at full pace again
    invalidate(a);
}

// The window's X: hidden near the clock (the first time, a notification says where it went and how to quit)
void hide_to_tray(App& a) {
    ShowWindow(a.hwnd, SW_HIDE);
    SetTimer(a.hwnd, 1, 2000, nullptr);   // hidden: the game looked at every 2 s, nothing drawn
    if (settings_value("tray_told") != "1") {
        tray_balloon(a, T(T_TRAY_TOLD), 0);
        save_settings_value("tray_told", "1");
    }
}

// Quit: from Esc, the tray's menu. Not while files are being written (the window stays)
void quit_app(App& a) {
    if (a.installing || a.up_busy == 2 || a.crash_busy || a.send_busy || a.un_busy) { show_window(a); return; }
    DestroyWindow(a.hwnd);
}

// After a look-up, the window hidden near the clock: one notification per new version (the suite's first, the Manager's at a
// later look-up), never an install
void notify_updates(App& a) {
    if (!a.tray) return;
    if (IsWindowVisible(a.hwnd) && !IsIconic(a.hwnd) && GetForegroundWindow() == a.hwnd) return;   // in front: the Home shows it
    const SuiteCheck& c = a.up_check;
    if (c.state == SuiteCheck::Available && settings_value("notified_suite") != c.latest) {
        save_settings_value("notified_suite", c.latest);
        suite_log(a.game_dir, "notification: SF6 OVERDRIVE EDITION " + c.latest + " is out");
        tray_balloon(a, T(T_TRAY_SUITE, {c.latest}), 1);
    } else if (a.self_check.state == SelfCheck::Available && settings_value("notified_self") != a.self_check.latest) {
        save_settings_value("notified_self", a.self_check.latest);
        tray_balloon(a, T(T_TRAY_SELF, {a.self_check.latest}), 2);
    }
}

void set_page(App& a, int page);
void launch_game(App& a);

void tray_menu(App& a, int x, int y) {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, 1, T(T_TRAY_OPEN).c_str());
    AppendMenuW(m, MF_STRING | (a.game_dir.empty() || a.game_running ? MF_GRAYED : 0), 2, T(T_H_LAUNCH).c_str());
    AppendMenuW(m, MF_STRING | (a.up_busy ? MF_GRAYED : 0), 3, T(T_TRAY_CHECK).c_str());
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, 4, T(T_H_QUIT).c_str());
    SetMenuDefaultItem(m, 1, FALSE);
    SetForegroundWindow(a.hwnd);   // else the menu stays open when clicked away
    const UINT cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | (language_rtl() ? TPM_LAYOUTRTL : 0), x, y, 0, a.hwnd, nullptr);
    DestroyMenu(m);
    PostMessageW(a.hwnd, WM_NULL, 0, 0);
    switch (cmd) {
        case 1: show_window(a); break;
        case 2: launch_game(a); break;
        case 3: queue_update_check(a, true); break;
        case 4: quit_app(a); break;
        default: break;
    }
}

void set_startup(App& a, bool on) {
    std::string why;
    const bool ok = pc_set_startup(on, &why);
    a.startup_on = pc_startup_on();
    a.pc_note = ok ? Msg() : Msg{T_REMOVE_FAILED, {cause(why)}};
    a.pc_note_error = !ok;
    invalidate(a);
}

// Options' "keep the mods already in the folders only in the pak": counted first, asked (Yes / No), then each one recorded as the
// ones the Manager installs are (keep_pak.hpp); the Slots Loader empties them at its next start or build
void keep_existing(App& a) {
    if (a.game_dir.empty()) return;
    const int n = keep_pak_existing(a.game_dir, false);
    a.pc_note_error = false;
    if (n <= 0) { a.pc_note = Msg{T_KEEPEXIST_NONE, {}}; invalidate(a); return; }
    dlg_open(a, DLG_KEEP, n);   // Yes goes on in keep_existing_yes (dlg_press)
}

void keep_existing_yes(App& a) {
    const int done = keep_pak_existing(a.game_dir, true);
    a.pc_note = done > 0 ? (done == 1 ? Msg{T_KEEPEXIST_DONE_ONE, {}} : Msg{T_KEEPEXIST_DONE, {std::to_string(done)}}) : Msg{T_KEEPEXIST_NONE, {}};
    invalidate(a);
}

// Options' Remove from this PC: asked first; the running copy being the installed one, the window closes (the copy is deleted
// once it has)
void remove_from_pc(App& a) {
    if (!pc_any()) return;
    dlg_open(a, DLG_REMOVE);   // Yes goes on in remove_yes (dlg_press)
}

void remove_yes(App& a) {
    const PcRemove r = pc_remove();
    a.startup_on = pc_startup_on();
    a.pc_note = r.ok ? Msg{T_REMOVE_DONE, {}} : Msg{T_REMOVE_FAILED, {cause(r.why)}};
    a.pc_note_error = !r.ok;
    if (r.deferred) { tray_remove(a); DestroyWindow(a.hwnd); return; }
    invalidate(a);
}

// ---- More > Uninstall (uninstall.hpp): its own page of tick rows, asked in the Manager's own dialogs, run off the window's thread
// with its progress, then what it did, Steam's check and the Manager's own removal, one panel after the other ----

void uninstall_ask_ref(App& a);
void uninstall_ask_hollow(App& a);
void uninstall_confirm(App& a);
void uninstall_go(App& a);

// The rows that can be ticked now: the suite when it is in the game folder, the Manager when it is on this PC, the mods when a mod
// folder is there, everything when one of them or the suite's data is; Steam's check with the suite ticked; the action row when
// something is ticked
bool un_row_on(const App& a, int row) {
    const bool game = !a.game_dir.empty();
    switch (row) {
        case UN_SUITE: return game && a.un_scan.suite;
        case UN_MANAGER: return pc_any();
        case UN_MODS: return game && !a.un_scan.mod_folders.empty();
        case UN_ALL: return un_row_on(a, UN_SUITE) || un_row_on(a, UN_MANAGER) || un_row_on(a, UN_MODS) || (game && a.un_scan.data);
        case UN_STEAM: return a.un_tick[UN_SUITE];
        case UN_GO: for (bool t : a.un_tick) if (t) return true; return false;
        default: return false;
    }
}

// What the game folder holds, looked at again; a row that cannot be ticked any more is unticked
void un_rescan(App& a) {
    a.un_scan = a.game_dir.empty() ? UninstallScan() : uninstall_scan(a.game_dir);
    for (int k = 0; k < UN_ALL; ++k) if (!un_row_on(a, k)) a.un_tick[k] = false;
    if (!un_row_on(a, UN_ALL)) a.un_tick[UN_ALL] = false;
}

// The page opened: the folder looked at, the rows as they start (the suite ticked when it is there, the rest not; Steam's check
// On unless other mods are there: Steam puts back what they changed)
void un_enter(App& a) {
    a.un_stage = 0;
    a.un_sel = 0;
    for (bool& t : a.un_tick) t = false;
    a.un_note.clear();
    a.un_note_error = false;
    un_rescan(a);
    a.un_tick[UN_SUITE] = un_row_on(a, UN_SUITE);
    a.un_verify = !a.un_scan.others;
    if (!a.un_tick[UN_SUITE]) a.un_sel = un_row_on(a, UN_MODS) ? UN_MODS : un_row_on(a, UN_MANAGER) ? UN_MANAGER : UN_SUITE;
}

// A tick row switched (a click, Space, Enter): Everything ticks or unticks the three above it, one of them unticked
// unticks Everything
void un_toggle(App& a, int row) {
    if (a.un_stage != 0 || a.un_busy || a.dlg.open || !un_row_on(a, row)) return;
    a.un_note.clear();
    if (row == UN_STEAM) a.un_verify = !a.un_verify;
    else if (row == UN_ALL) {
        const bool on = !a.un_tick[UN_ALL];
        a.un_tick[UN_ALL] = on;
        for (int k = 0; k < UN_ALL; ++k) a.un_tick[k] = on && un_row_on(a, k);
    } else if (row >= 0 && row < UN_ALL) {
        a.un_tick[row] = !a.un_tick[row];
        if (!a.un_tick[row]) a.un_tick[UN_ALL] = false;
    }
    invalidate(a);
}

// Why it cannot start now (the footer says it), or false: the game runs, an install, an update or a pak build is on its way
bool uninstall_refused(App& a) {
    const PakBuildView::State b = pak_build_view().state;
    const bool running = a.opt.running >= 0 ? a.opt.running != 0 : game_process_running();
    if (running) a.un_note = {Msg{T_UNINSTALL_CLOSE_GAME, {}}};
    else if (a.installing || a.up_busy == 2 || b == PakBuildView::Building || b == PakBuildView::Waiting) a.un_note = {Msg{T_UNINSTALL_WAIT, {}}};
    else return false;
    a.un_note_error = true;
    invalidate(a);
    return true;
}

// F (or the action row): the folder looked at again, then a. REFramework (with the suite, dinput8.dll there), b. the mods that
// would be lost (the costume pak their only copy), c. what goes, listed, d. the run (the Manager alone: its panel at once)
void uninstall_start(App& a) {
    if (a.un_stage != 0 || a.un_busy || a.dlg.open || !un_row_on(a, UN_GO)) return;
    a.un_note.clear();
    a.un_note_error = false;
    const bool files = a.un_tick[UN_SUITE] || a.un_tick[UN_MODS] || a.un_tick[UN_ALL];
    if (files && uninstall_refused(a)) return;
    if (files) un_rescan(a);
    if (!un_row_on(a, UN_GO)) { invalidate(a); return; }
    uninstall_ask_ref(a);
}

void uninstall_ask_ref(App& a) {
    a.un_remove_ref = false;
    if (!a.un_tick[UN_SUITE] || !(a.un_scan.dinput8 || a.un_scan.ref_backup)) { uninstall_ask_hollow(a); return; }
    std::wstring more = T(a.un_scan.ref_backup ? T_UNINSTALL_REF_BACKUP : T_UNINSTALL_REF_MORE);
    if (!a.un_scan.other_mods.empty()) more += L" " + T(T_UNINSTALL_REF_OTHERS, {std::to_string(a.un_scan.other_mods.size())});
    // Remove first when everything goes and no other REFramework mod is there, else Keep
    const int focus = a.un_tick[UN_ALL] && a.un_scan.other_mods.empty() ? 1 : 0;
    dlg_ask(a, T(T_UNINSTALL_REF_Q), more, {T(T_B_KEEP), T(T_B_REMOVE)}, focus, [](App& a, int b) {
        a.un_remove_ref = b == 1;
        uninstall_ask_hollow(a);
    });
}

void uninstall_ask_hollow(App& a) {
    if (!(a.un_tick[UN_SUITE] || a.un_tick[UN_MODS]) || !a.un_scan.hollow_at_risk) { uninstall_confirm(a); return; }
    const size_t n = a.un_scan.hollow.size();
    dlg_ask(a, n == 1 ? T(T_UNINSTALL_HOLLOW_ONE) : T(T_UNINSTALL_HOLLOW, {std::to_string(n)}), T(T_UNINSTALL_HOLLOW_MORE),
            {T(T_B_UNINSTALL_ANYWAY), T(T_H_CANCEL)}, 1, [](App& a, int b) { if (b == 0) uninstall_confirm(a); });
}

// The last question: what goes, one line each
void uninstall_confirm(App& a) {
    std::wstring list;
    auto add = [&](const std::wstring& s) { list += (list.empty() ? L"" : L"\n") + std::wstring(L"\u2022  ") + s; };
    if (a.un_tick[UN_SUITE]) add(T(T_UN_ITEM_SUITE));
    if (a.un_tick[UN_SUITE] && a.un_remove_ref) add(T(a.un_scan.ref_backup ? T_UN_ITEM_REF_BACK : T_UN_ITEM_REF));
    if (a.un_tick[UN_MODS]) add(T(T_UN_ITEM_MODS, {std::to_string(a.un_scan.mod_folders.size())}));
    if (a.un_tick[UN_ALL] && a.un_scan.data) add(T(T_UN_ITEM_DATA));
    if (a.un_tick[UN_MANAGER]) add(T(T_UN_ITEM_MANAGER));
    if (a.un_tick[UN_SUITE] && a.un_verify) add(T(T_UN_ITEM_STEAM));
    dlg_ask(a, T(T_UN_CONFIRM_Q), list, {T(T_V_UNINSTALL), T(T_H_CANCEL)}, 1, [](App& a, int b) { if (b == 0) uninstall_go(a); });
}

// The run, on a thread of its own (the Recycle Bin may take a while; the window keeps painting): MSG_UNINSTALL_PROGRESS says where
// it is, MSG_UNINSTALL brings the result. The Manager alone: no run, its panel at once
void uninstall_go(App& a) {
    if (a.un_busy || a.un_stage != 0) return;
    a.un_manager = a.un_tick[UN_MANAGER];
    a.un_mgr_fail.clear();
    UninstallChoice ch;
    ch.suite = a.un_tick[UN_SUITE];
    ch.mods = a.un_tick[UN_MODS];
    ch.data = a.un_tick[UN_ALL] && a.un_scan.data;
    ch.remove_ref = a.un_remove_ref;
    ch.hollow_ok = true;   // asked above
    a.un_ran = ch.suite || ch.mods || ch.data;
    if (!a.un_ran) {
        if (!a.un_manager) return;
        a.un_result = UninstallResult();
        a.un_stage = 4;
        invalidate(a);
        return;
    }
    if (a.game_dir.empty() || uninstall_refused(a)) return;
    const HWND h = a.hwnd;
    if (!h) return;   // a screenshot: never run here (run_shot runs it in line)
    finalize_removals(a);   // the mods removed a moment ago go to the Recycle Bin first (their holding folder is the suite's)
    a.un_busy = true;
    a.un_stage = 1;
    a.un_done = a.un_total = 0;
    const std::wstring game = a.game_dir;
    const int running = a.opt.running;
    std::thread([h, game, ch, running] {
        const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));   // the Recycle Bin (the shell's file operation)
        const UninstallProgress progress = [h](int done, int total) { PostMessageW(h, MSG_UNINSTALL_PROGRESS, (WPARAM)done, (LPARAM)total); };
        auto* r = new UninstallResult(uninstall_run(game, ch, running, h, progress));
        if (com) CoUninitialize();
        if (!PostMessageW(h, MSG_UNINSTALL, 0, (LPARAM)r)) delete r;
    }).detach();
    invalidate(a);
}

// The run is over: what it did stays on the page (uninstall_page), the game folder read again as if it had just been chosen (the
// Home, the Installed page); the mods taken out from under a suite that stays: its paks built again without them
void uninstall_done(App& a, UninstallResult& r) {
    a.un_busy = false;
    a.un_result = std::move(r);
    a.un_stage = 2;
    a.un_done = a.un_total = std::max(a.un_total, 1);
    if (!a.un_result.refused.empty()) { invalidate(a); return; }
    a.home_done = false;
    a.home_left.clear();
    a.home_list = false;
    set_game_dir(a, a.game_dir);   // what the folder holds now: looked at again (a look-up of before is ignored: a new generation)
    a.kept_zip = has_kept_zip(a);
    if (a.un_result.recycled_mods > 0 && uninstall_present(a.game_dir) && uninstall_scan(a.game_dir).suite && a.hwnd)
        pak_build_request(a.hwnd, a.game_dir, "mods removed");
    invalidate(a);
}

// The panel's button (F): Next goes to Steam's check (asked now), then to the Manager's removal; Close removes the Manager and
// closes the window; Done goes to the Home. A refused run goes back to the rows
void uninstall_next(App& a) {
    if (a.un_busy || a.dlg.open) return;
    const UninstallResult& r = a.un_result;
    if (a.un_stage == 2 && !r.refused.empty()) { a.un_stage = 0; un_rescan(a); invalidate(a); return; }
    const bool steam = a.un_ran && a.un_tick[UN_SUITE] && a.un_verify;
    const bool manager = a.un_manager && r.errors.empty() && a.un_mgr_fail.empty();   // stays while files did not go: uninstall again
    if (a.un_stage == 2 && steam) {
        uninstall_verify_steam(a.un_result);
        a.un_stage = 3;
    } else if ((a.un_stage == 2 || a.un_stage == 3) && manager) {
        a.un_stage = 4;
    } else if (a.un_stage == 4 && a.un_mgr_fail.empty()) {
        const PcRemove pr = pc_remove();
        if (!pr.ok) { a.un_mgr_fail = pr.why; a.startup_on = pc_startup_on(); invalidate(a); return; }
        tray_remove(a);
        DestroyWindow(a.hwnd);
        return;
    } else {
        a.un_stage = 0;
        set_page(a, 4);
        return;
    }
    invalidate(a);
}

// The panel's button: what it says now
TextId uninstall_button(const App& a) {
    const UninstallResult& r = a.un_result;
    if (a.un_stage == 2 && !r.refused.empty()) return T_H_BACK;
    const bool steam = a.un_ran && a.un_tick[UN_SUITE] && a.un_verify;
    const bool manager = a.un_manager && r.errors.empty() && a.un_mgr_fail.empty();
    if (a.un_stage == 4) return a.un_mgr_fail.empty() ? T_B_CLOSE : T_B_DONE;
    if ((a.un_stage == 2 && (steam || manager)) || (a.un_stage == 3 && manager)) return T_B_NEXT;
    return T_B_DONE;
}

void dlg_close(App& a) {
    if (!a.dlg.open) return;
    a.dlg.open = false;
    invalidate(a);
}

// A button pressed: the dialog closes first, then what Yes stands for
void dlg_press(App& a, int i) {
    if (!a.dlg.open || i < 0 || i >= (int)a.dlg.btn.size()) return;
    const int kind = a.dlg.kind;
    std::function<void(App&, int)> on = std::move(a.dlg.on);
    dlg_close(a);
    if (on) { on(a, i); return; }   // its own buttons (dlg_ask)
    if (i != 0) return;   // No
    if (kind == DLG_KEEP) keep_existing_yes(a);
    else if (kind == DLG_REMOVE) remove_yes(a);
    else if (kind == DLG_LOST_DIFF) lost_diff_yes(a);
}

// ---- More > Hitbox Colours (hitbox_colours.hpp): the Training Lab's box colours, read when the page opens, written at each
// change (a gauge the mouse drags, an arrow key held: when it is let go) ----

int hb_kind(const App& a) { return kHbOrder[std::max(0, std::min(a.hb_sel, bc::kCount - 1))]; }
// Something can be changed: a game folder with the Training Lab in it, its settings file readable
bool hb_editable(const App& a) { return !a.game_dir.empty() && a.hb.installed && !a.hb.error; }
void hb_sync_hsv(App& a, int k) { hb_rgb_to_hsv(a.hb.table.c[k].rgb, a.hb_hsv[k][0], a.hb_hsv[k][1], a.hb_hsv[k][2]); }

// The settings file read again: what the page shows is what the file gives
void hb_reload(App& a) {
    a.hb = hb_load(a.game_dir);
    for (int k = 0; k < bc::kCount; ++k) hb_sync_hsv(a, k);
    a.hb_drag = -1;
    a.hb_drag_dirty = false;
}

// The page opened (or the game folder changed on it): the cursor on the first kind, in the list
void hb_enter(App& a) {
    hb_reload(a);
    a.hb_sel = 0;
    a.hb_panel = false;
    a.hb_row = 0;
    a.hb_scroll = 0;
    a.hb_note = a.hb.error ? Msg{T_HB_FAILED, {win_error(a.hb.error)}} : Msg();
}

// The table written. Not written: the footer says why, and the page shows the file's own colours again
void hb_write(App& a) {
    unsigned long e = 0;
    const HbSave s = hb_save(a.game_dir, a.hb.table, &e);
    a.hb_drag_dirty = false;
    a.hb_note = Msg();
    if (s != HbSave::Ok) {
        hb_reload(a);
        // no game folder / no Training Lab there: the footer's own line says it; a file that is no settings file: Windows' words for it
        if (s != HbSave::NotInstalled) a.hb_note = Msg{T_HB_FAILED, {win_error(s == HbSave::NotSettings ? ERROR_INVALID_DATA : e)}};
    }
    invalidate(a);
}

// A gauge's range: the hue 0 - 359, the outline's thickness 1 - 6 pixels, the others 0 - 100
int hb_min(int row) { return row == HB_LINE ? (int)bc::kLineMin : 0; }
int hb_max(int row) { return row == HB_HUE ? 359 : row == HB_LINE ? (int)bc::kLineMax : 100; }
int hb_value(const App& a, int row) {
    const int k = hb_kind(a);
    if (row == HB_LINE) return hb_line(a.hb, k);   // its own thickness, else the display's
    return row == HB_ALPHA ? hb_alpha_to_percent(a.hb.table.c[k].alpha) : a.hb_hsv[k][std::max(0, std::min(row, 2))];
}
// What a held gauge or a held arrow key changed and did not write yet: written now
void hb_flush(App& a) { if (a.hb_drag_dirty) hb_write(a); }

// A gauge of the selected kind set (held inside its range). save false: the mouse is dragging it or an arrow key is held, written
// when it is let go (hb_flush)
void hb_set(App& a, int row, int value, bool save = true) {
    if (!hb_editable(a) || row < HB_HUE || row > HB_LINE) return;
    const int k = hb_kind(a);
    value = std::max(hb_min(row), std::min(value, hb_max(row)));
    if (value == hb_value(a, row)) return;
    if (row == HB_ALPHA) a.hb.table.c[k].alpha = hb_percent_to_alpha(value);
    else if (row == HB_LINE) a.hb.table.c[k].line = hb_line_value(a.hb, value);   // the display's own thickness: none of its own kept
    else {
        a.hb_hsv[k][row] = value;
        a.hb.table.c[k].rgb = hb_hsv_to_rgb(a.hb_hsv[k][0], a.hb_hsv[k][1], a.hb_hsv[k][2]);
    }
    if (save) hb_write(a);
    else a.hb_drag_dirty = true;
    invalidate(a);
}
// The arrows: d steps (the hue goes round)
void hb_step(App& a, int row, int d, bool save = true) {
    int v = hb_value(a, row) + d;
    if (row == HB_HUE) v = ((v % 360) + 360) % 360;
    hb_set(a, row, v, save);
}
// The value under the mouse on a gauge's track
int hb_value_at(const App& a, int row, float x) {
    const D2D1_RECT_F& t = a.hb_track[row];
    if (t.right <= t.left) return hb_value(a, row);
    return hb_min(row) + (int)std::lround(std::max(0.f, std::min(1.f, (x - t.left) / (t.right - t.left))) * (hb_max(row) - hb_min(row)));
}
void hb_drag_end(App& a) {
    if (a.hb_drag < 0) return;
    a.hb_drag = -1;
    hb_flush(a);
    invalidate(a);
}

// A kind back to its default colour, opacity and outline thickness (k < 0: every kind)
void hb_reset(App& a, int k) {
    if (!hb_editable(a)) return;
    for (int i = 0; i < bc::kCount; ++i)
        if (k < 0 || i == k) { a.hb.table.c[i] = bc::Colour{bc::kKinds[i].rgb, bc::kKinds[i].alpha}; hb_sync_hsv(a, i); }
    hb_write(a);
}
// Reset All: asked first (No by default); nothing to ask when every kind is at its default
void hb_reset_all(App& a) {
    if (!hb_editable(a) || a.hb.table.all_default()) return;
    dlg_ask(a, T(T_HB_RESET_ALL_Q), L"", {T(T_YES), T(T_NO)}, 1, [](App& app, int btn) { if (btn == 0) hb_reset(app, -1); });
}

// The list's cursor on a row (the keys back in the list), kept in sight
void hb_select(App& a, int i, bool panel = false) {
    hb_flush(a);
    i = std::max(0, std::min(i, bc::kCount - 1));
    if (a.hb_sel != i || a.hb_panel != panel) a.sel_t0 = now_s();
    a.hb_sel = i;
    a.hb_panel = panel && hb_editable(a);
    const float rh = 38.f, gap = 4.f, t0 = i * (rh + gap), t1 = t0 + rh;
    if (a.hb_view > 0) {
        if (t0 < a.hb_scroll) a.hb_scroll = t0;
        if (t1 > a.hb_scroll + a.hb_view) a.hb_scroll = t1 - a.hb_view;
    }
    invalidate(a);
}
// The panel's cursor on a row
void hb_focus(App& a, int row) {
    if (!hb_editable(a)) return;
    hb_flush(a);
    row = std::max(0, std::min(row, HB_ROWS - 1));
    if (!a.hb_panel || a.hb_row != row) a.sel_t0 = now_s();
    a.hb_panel = true;
    a.hb_row = row;
    invalidate(a);
}

// ---- the Home: SF6 OVERDRIVE EDITION installed in one press, or chosen from its list ----

// A package of the release on in the list: the player's choice, else on unless an earlier choice left it out (settings.ini
// left_out; with nothing of the suite installed everything is on again: INSTALL EVERYTHING)
bool home_is_on(const App& a, const SuitePackage& p) {
    auto it = a.home_on.find(p.id);
    if (it != a.home_on.end()) return it->second;
    return a.up_check.state == SuiteCheck::NotInstalled || p.present || !suite_left_out(p.id);
}

// The names of the mods suite_missing gives, "SF6 Color Mod, SF6 Profile Mod"
std::string home_names(const App& a, const std::vector<std::string>& ids) {
    std::string s;
    for (auto& p : a.up_check.packages)
        if (std::find(ids.begin(), ids.end(), p.id) != ids.end()) s += (s.empty() ? "" : ", ") + p.name;
    return s;
}

// Mods missing that the big button can add (never to a Slotsloader Manager's install)
bool home_can_add(const App& a) { return !a.up_check.manager && !suite_missing(a.up_check).empty(); }

// What the list's choice installs: the ids on, REFramework, the Native Core, what they need
std::vector<std::string> home_chosen(const App& a) {
    std::vector<std::string> on;
    for (auto& p : a.up_check.packages) if (home_is_on(a, p)) on.push_back(p.id);
    return suite_choice_closure(a.up_check, on);
}

bool has_id(const std::vector<std::string>& v, const std::string& id) { return std::find(v.begin(), v.end(), id) != v.end(); }

// The list's rows: REFramework (when the release ships it), the release's packages, the INSTALL row
struct HomeRow { int pkg = -1; bool base = false, install = false; };
std::vector<HomeRow> home_rows(const App& a) {
    std::vector<HomeRow> r;
    if (a.up_check.has_base) r.push_back({-1, true, false});
    for (int i = 0; i < (int)a.up_check.packages.size(); ++i) r.push_back({i, false, false});
    r.push_back({-1, false, true});
    return r;
}

// What a row of the list says: a choice (On / Off), or a state the player cannot change
enum class RowState { On, Off, Required, Present, Installed, Update, Manager, ByHand };
RowState home_row_state(const App& a, const HomeRow& r, const std::vector<std::string>& chosen) {
    const SuiteCheck& c = a.up_check;
    if (r.base) return c.base_present ? RowState::Present : RowState::Required;
    const SuitePackage& p = c.packages[r.pkg];
    if (p.managed) return RowState::Manager;
    if (p.present) {
        if (p.installed.empty()) return RowState::ByHand;
        return sf6up::newer(p.version, p.installed) ? RowState::Update : RowState::Installed;
    }
    if (c.manager) return RowState::Manager;                       // nothing is added to the Slotsloader Manager's install
    if (!home_is_on(a, p) && has_id(chosen, p.id)) return RowState::Required;   // needed by a package on
    if (p.id == "native_core") return RowState::Required;
    return home_is_on(a, p) ? RowState::On : RowState::Off;
}

// What the list's choice downloads: the zips, the mods among them, their bytes
struct HomePreview { int zips = 0, mods = 0; int64_t bytes = 0; };
HomePreview home_preview(const App& a) {
    HomePreview h;
    const SuiteCheck& c = a.up_check;
    const std::vector<std::string> chosen = home_chosen(a);
    if (c.has_base && !c.base_present && has_id(chosen, kBaseId)) { ++h.zips; h.bytes += c.base.size; }
    for (auto& p : c.packages) {
        if (p.managed) continue;
        const bool get = p.present ? !p.installed.empty() && sf6up::newer(p.version, p.installed) : !c.manager && has_id(chosen, p.id);
        if (get) { ++h.zips; ++h.mods; h.bytes += p.size; }
    }
    return h;
}

// "34.2 MB" in the language of the moment (its decimal mark: a comma where the language writes one)
std::string home_mb(int64_t bytes) {
    char b[32];
    snprintf(b, sizeof b, "%.1f", bytes / 1048576.0);
    std::string v = b;
    static const char* const comma[] = { "fr", "it", "de", "es", "es-419", "ru", "pl", "pt" };
    for (const char* l : comma) if (std::string(language()) == l) { const size_t d = v.find('.'); if (d != std::string::npos) v[d] = ','; }
    return tr(T_HOME_MB, {v});
}

void CALLBACK on_game_gone(PVOID ctx, BOOLEAN) { PostMessageW(static_cast<HWND>(ctx), MSG_GAME_GONE, 0, 0); }

void stop_game_watch(App& a) {
    if (a.game_wait) { UnregisterWaitEx(a.game_wait, INVALID_HANDLE_VALUE); a.game_wait = nullptr; }
    if (a.game_proc) { CloseHandle(a.game_proc); a.game_proc = nullptr; }
}

// The game's process waited on (an event, no polling): MSG_GAME_GONE once it ends. False: no process to wait on (tests:
// --running gives no real one)
bool watch_game(App& a) {
    stop_game_watch(a);
    if (!a.hwnd || a.opt.running >= 0) return false;
    HANDLE h = static_cast<HANDLE>(game_process_handle());
    if (!h) return false;
    if (!RegisterWaitForSingleObject(&a.game_wait, h, on_game_gone, a.hwnd, INFINITE, WT_EXECUTEONLYONCE)) {
        a.game_wait = nullptr;
        CloseHandle(h);
        return false;
    }
    a.game_proc = h;
    return true;
}

void home_install(App& a, bool choice, int ref);

// The install asked while the game runs: said on the Home, started by itself once the game's process ends
void home_wait_start(App& a, bool choice) {
    a.home_wait = true;
    a.home_wait_choice = choice;
    a.up_fail.clear();
    suite_log(a.game_dir, "install asked while the game runs: it starts once the game is closed");
    if (!watch_game(a) && a.hwnd && a.opt.running < 0) PostMessageW(a.hwnd, MSG_GAME_GONE, 0, 0);   // gone in between
    invalidate(a);
}

void home_wait_cancel(App& a) {
    stop_game_watch(a);
    a.home_wait = false;
    suite_log(a.game_dir, "the wait for the game to close was cancelled by the player");
    invalidate(a);
}

// MSG_GAME_GONE (or the two-second look at the game when no wait could be placed): the install goes on, unless another
// copy of the game still runs (then that one is waited on)
void game_gone(App& a) {
    stop_game_watch(a);
    if (!a.home_wait) return;
    check_game(a, true);
    if (a.opt.running < 0 && game_process_running()) {
        if (!watch_game(a)) suite_log(a.game_dir, "the game still runs and cannot be waited on: its next look (every 2 s) goes on");
        return;
    }
    a.home_wait = false;
    suite_log(a.game_dir, "the game was closed: the install starts");
    home_install(a, a.home_wait_choice);
}

// The Home's install: choice, the list's choice (with what it needs, REFramework where there is none; a REFramework already there
// compared first, ref_ask_dialog); else the update the look-up offers (as the Options row and the game's box install it). Never
// while the game runs: then it waits for it. ref: the REFramework question's answer (UpdateJob::ref)
void home_install(App& a, bool choice, int ref) {
    if (!a.updater || a.up_busy || a.installing || a.un_busy || a.game_dir.empty() || !a.up_check.plan) return;
    const bool running = a.opt.running >= 0 ? a.opt.running == 1 : game_process_running();
    if (running) { a.game_running = true; home_wait_start(a, choice); return; }
    a.up_note = Msg();
    a.up_fail.clear();
    a.home_done = false;
    a.home_left.clear();
    a.up_progress.reset();
    UpdateJob j;
    j.kind = 1;
    j.gen = a.gen;
    j.game_dir = a.game_dir;
    j.check = a.up_check;
    j.lang = language();
    j.progress = &a.up_progress;
    j.assets = a.opt.assets;
    j.home = choice;
    if (choice) j.chosen = home_chosen(a);
    // the big button's install of missing mods or an update: a REFramework already there is not in question (the list's install asks)
    if (choice && !a.home_list && a.up_check.state != SuiteCheck::NotInstalled && a.up_check.base_present)
        j.chosen.erase(std::remove(j.chosen.begin(), j.chosen.end(), std::string(kBaseId)), j.chosen.end());
    j.ref = ref;
    a.up_self = false;
    a.up_home = true;
    a.up_busy = 2;
    a.updater->push(std::move(j));
    invalidate(a);
}

// The big button: what the Home's state calls for
void home_main(App& a) {
    const SuiteCheck& c = a.up_check;
    if (a.home_wait) { home_wait_cancel(a); return; }
    if (a.up_busy == 2) return;
    if (a.game_dir.empty()) { pick_game(a); return; }
    if (a.home_done) { launch_game(a); return; }
    if (a.up_busy == 1) return;
    switch (c.state) {
        case SuiteCheck::NotInstalled: home_install(a, true); break;
        case SuiteCheck::Available: home_install(a, home_can_add(a)); break;   // the missing mods with the update
        case SuiteCheck::Current: if (home_can_add(a)) home_install(a, true); else launch_game(a); break;
        default: queue_update_check(a, true); break;   // not read (no connection), turned off, no game folder yet
    }
}

// The list: open when the release was read (the packages to choose from)
bool home_list_ready(const App& a) { return !a.game_dir.empty() && !a.up_check.packages.empty() && !a.home_wait && a.up_busy != 2; }
void home_open_list(App& a, bool open) {
    if (open && !home_list_ready(a)) return;
    a.home_list = open;
    a.home_sel = 0;
    a.home_scroll = 0;
    a.sel_t0 = now_s();
    invalidate(a);
}

void home_select(App& a, int row) {
    const int n = (int)home_rows(a).size();
    if (!n) return;
    row = std::max(0, std::min(row, n - 1));
    if (row != a.home_sel) { a.home_sel = row; a.sel_t0 = now_s(); }
    // the row in sight (46 DIPs a row, the INSTALL row 12 lower)
    const float top = row * 46.f + (row == n - 1 ? 12.f : 0.f), bottom = top + (row == n - 1 ? 52.f : 40.f);
    if (top < a.home_scroll) a.home_scroll = top;
    if (bottom > a.home_scroll + a.home_view) a.home_scroll = bottom - a.home_view;
    invalidate(a);
}

// A row's choice changed (Install / Leave out); activate on the INSTALL row (Enter, a click): the install
void home_toggle(App& a, int row, bool activate) {
    const std::vector<HomeRow> rows = home_rows(a);
    if (row < 0 || row >= (int)rows.size()) return;
    home_select(a, row);
    if (rows[row].install) { if (activate) home_install(a, true); return; }
    if (rows[row].pkg < 0 || activate) return;   // Enter / a click on a mod's row: selected (its arrows, Space change it)
    const RowState st = home_row_state(a, rows[row], home_chosen(a));
    if (st != RowState::On && st != RowState::Off) return;
    const std::string& id = a.up_check.packages[rows[row].pkg].id;
    a.home_on[id] = st == RowState::Off;
    if (a.up_check.state != SuiteCheck::NotInstalled) suite_set_left_out(id, st != RowState::Off);   // there may be nothing to install after it
    invalidate(a);
}

// The exe as it is on disk now, started: after the sorter replaced itself
bool start_self() {
    const std::wstring exe = self_exe_path();
    if (exe.empty()) return false;
    std::wstring cmd = L"\"" + exe + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    pc_instance_release();   // the new exe is the instance now
    if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) { pc_instance_claim(); return false; }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

// Options: the selected row brought into view (where the last paint drew it)
void opt_visible(App& a) {
    if (a.opt_sel < 0 || a.opt_sel >= (int)a.opt_row_y.size() || a.opt_view <= 0) return;
    const auto [t0, t1] = a.opt_row_y[a.opt_sel];
    if (t1 <= t0) return;
    if (a.opt_sel == 0 || t0 < a.opt_scroll) a.opt_scroll = a.opt_sel == 0 ? 0.f : t0;
    if (t1 > a.opt_scroll + a.opt_view) a.opt_scroll = t1 - a.opt_view;
}

void select_option(App& a, int row) {
    if (a.opt_sel != row) { a.opt_sel = row; a.sel_t0 = now_s(); }
    opt_visible(a);
    invalidate(a);
}

// ---------------------------------------------------------------------------------------------
// Painting
// ---------------------------------------------------------------------------------------------

struct Painter {
    ID2D1RenderTarget* rt;
    ID2D1SolidColorBrush* br = nullptr;
    App& a;
    double t;

    Painter(ID2D1RenderTarget* r, App& app, double time) : rt(r), a(app), t(time) { rt->CreateSolidColorBrush(rgb(0xFFFFFF), &br); }
    ~Painter() { release(br); }

    ID2D1SolidColorBrush* B(uint32_t c, float al = 1.f) { br->SetColor(rgb(c, al)); return br; }

    void fill(const D2D1_RECT_F& r, uint32_t c, float al = 1.f) { rt->FillRectangle(r, B(c, al)); }
    void line(float x0, float y0, float x1, float y1, uint32_t c, float al = 1.f, float w = 1.f) {
        rt->DrawLine(D2D1::Point2F(x0, y0), D2D1::Point2F(x1, y1), B(c, al), w);
    }

    ID2D1PathGeometry* poly(std::initializer_list<D2D1_POINT_2F> pts) {
        ID2D1PathGeometry* g = nullptr;
        g_d2d->CreatePathGeometry(&g);
        ID2D1GeometrySink* s = nullptr;
        g->Open(&s);
        auto it = pts.begin();
        s->BeginFigure(*it, D2D1_FIGURE_BEGIN_FILLED);
        for (++it; it != pts.end(); ++it) s->AddLine(*it);
        s->EndFigure(D2D1_FIGURE_END_CLOSED);
        s->Close();
        s->Release();
        return g;
    }

    IDWriteTextLayout* layout(const std::wstring& s, IDWriteTextFormat* f, float w = 10000.f, float h = 100.f) {
        IDWriteTextLayout* l = nullptr;
        g_dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f, std::max(1.f, w), std::max(1.f, h), &l);
        if (l && rtl_text(s)) {
            l->SetReadingDirection(DWRITE_READING_DIRECTION_RIGHT_TO_LEFT);
            const DWRITE_TEXT_ALIGNMENT al = f->GetTextAlignment();
            if (al == DWRITE_TEXT_ALIGNMENT_LEADING) l->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
            else if (al == DWRITE_TEXT_ALIGNMENT_TRAILING) l->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        }
        return l;
    }
    float text_w(const std::wstring& s, IDWriteTextFormat* f) {
        IDWriteTextLayout* l = layout(s, f);
        if (!l) return 0;
        DWRITE_TEXT_METRICS m{};
        l->GetMetrics(&m);
        l->Release();
        return m.widthIncludingTrailingWhitespace;
    }
    float text_h(const std::wstring& s, IDWriteTextFormat* f, float w) {
        IDWriteTextLayout* l = layout(s, f, w, 10000.f);
        if (!l) return 0;
        DWRITE_TEXT_METRICS m{};
        l->GetMetrics(&m);
        l->Release();
        return m.height;
    }
    void text(const std::wstring& s, IDWriteTextFormat* f, float x, float y, float w, float h, uint32_t c, float al = 1.f) {
        IDWriteTextLayout* l = layout(s, f, w, h);
        if (!l) return;
        rt->DrawTextLayout(D2D1::Point2F(x, y), l, B(c, al), D2D1_DRAW_TEXT_OPTIONS_CLIP);
        l->Release();
    }

    // The game's page titles: capitals, the first letter of each word taller ("PARAMETRES DE COMBAT")
    float small_caps(const std::wstring& s, IDWriteTextFormat* f, float big_size, float small_size, float x, float y, uint32_t c,
                     float spacing, bool centre = false, bool draw = true) {
        const std::wstring u = upper(s);
        IDWriteTextLayout* l = layout(u, f, 10000.f, big_size * 1.6f);
        if (!l) return 0;
        bool uncased = false;
        for (wchar_t ch : u) if (uncased_letter(ch)) { uncased = true; break; }
        if (uncased) {
            // No capitals to play with (Japanese, Chinese, Korean, Arabic): the whole title at one size, between the two
            l->SetFontSize(small_size + (big_size - small_size) * 0.55f, DWRITE_TEXT_RANGE{0, (UINT32)u.size()});
            if (rtl_text(u)) spacing = 0;   // Arabic letters join: spacing would break the words
        } else {
            bool word_start = true;
            for (UINT32 i = 0; i < u.size(); ++i) {
                const bool space = u[i] == L' ' || u[i] == L'-';   // "MOD-SORTIERER": two words
                if (!space && !word_start) l->SetFontSize(small_size, DWRITE_TEXT_RANGE{i, 1});
                word_start = space;
            }
        }
        IDWriteTextLayout1* l1 = nullptr;
        if (SUCCEEDED(l->QueryInterface(__uuidof(IDWriteTextLayout1), reinterpret_cast<void**>(&l1))) && l1) {
            l1->SetCharacterSpacing(0, spacing, 0, DWRITE_TEXT_RANGE{0, (UINT32)u.size()});
            l1->Release();
        }
        DWRITE_TEXT_METRICS m{};
        l->GetMetrics(&m);
        const float w = m.widthIncludingTrailingWhitespace - spacing;
        if (draw) rt->DrawTextLayout(D2D1::Point2F(centre ? x - w / 2 : x, y), l, B(c), D2D1_DRAW_TEXT_OPTIONS_NONE);
        l->Release();
        return w;
    }

    // A thin line with the small squares the game puts at its ends
    void rule(float x0, float y, float x1, float al = 0.85f) {
        line(x0, y + 0.5f, x1, y + 0.5f, kLine, al);
        fill(D2D1::RectF(x0 - 1.5f, y - 1.f, x0 + 1.5f, y + 2.f), 0xD8D8D8, al);
        fill(D2D1::RectF(x1 - 1.5f, y - 1.f, x1 + 1.5f, y + 2.f), 0xD8D8D8, al);
    }
    void vrule(float x, float y0, float y1, float al = 0.75f) {
        line(x + 0.5f, y0, x + 0.5f, y1, kLine, al);
        fill(D2D1::RectF(x - 1.f, y0 - 1.5f, x + 2.f, y0 + 1.5f), 0xD8D8D8, al);
        fill(D2D1::RectF(x - 1.f, y1 - 1.5f, x + 2.f, y1 + 1.5f), 0xD8D8D8, al);
    }

    // ---- the background: deep navy, lighter towards the right, two faint diagonal light shafts ----
    void background() {
        ID2D1LinearGradientBrush* g = nullptr;
        ID2D1GradientStopCollection* st = nullptr;
        D2D1_GRADIENT_STOP s[3] = { {0.f, rgb(kBgA)}, {0.55f, rgb(0x0C1022)}, {1.f, rgb(kBgB)} };
        rt->CreateGradientStopCollection(s, 3, &st);
        rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, 0), D2D1::Point2F(a.W, a.H)), st, &g);
        rt->FillRectangle(D2D1::RectF(0, 0, a.W, a.H), g);
        release(g);
        release(st);
        auto shaft = [&](float x0, float x1, float x2, float x3, uint32_t c, float al) {
            ID2D1PathGeometry* p = poly({D2D1::Point2F(x0, 0), D2D1::Point2F(x1, 0), D2D1::Point2F(x2, a.H), D2D1::Point2F(x3, a.H)});
            rt->FillGeometry(p, B(c, al));
            release(p);
        };
        shaft(a.W * 0.62f, a.W * 0.80f, a.W * 0.52f, a.W * 0.34f, 0x3A4A86, 0.10f);
        shaft(a.W * 0.86f, a.W * 1.02f, a.W * 0.80f, a.W * 0.66f, 0x4A5A9A, 0.09f);
        shaft(a.W * 0.20f, a.W * 0.27f, a.W * 0.05f, a.W * -0.02f, 0x33407A, 0.06f);
        // a soft glow at the top right, as the game's page is lit from there
        ID2D1RadialGradientBrush* rg = nullptr;
        D2D1_GRADIENT_STOP rs[2] = { {0.f, rgb(0x4B5CA0, 0.22f)}, {1.f, rgb(0x4B5CA0, 0.f)} };
        rt->CreateGradientStopCollection(rs, 2, &st);
        rt->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(D2D1::Point2F(a.W * 0.92f, a.H * 0.05f), D2D1::Point2F(0, 0),
                                                                          a.W * 0.55f, a.H * 0.8f), st, &rg);
        rt->FillRectangle(D2D1::RectF(0, 0, a.W, a.H), rg);
        release(rg);
        release(st);
    }

    // ---- the selected look: white to light blue, faint crystal facets, the blue bar at the left ----
    void selected_fill(ID2D1Geometry* shape, const D2D1_RECT_F& r, bool bar = true) {
        ID2D1LinearGradientBrush* g = nullptr;
        ID2D1GradientStopCollection* st = nullptr;
        D2D1_GRADIENT_STOP s[4] = { {0.f, rgb(0xEEF2F7)}, {0.45f, rgb(0xD4E3F8)}, {0.78f, rgb(0xEAF1F9)}, {1.f, rgb(0xD5E1EF)} };
        rt->CreateGradientStopCollection(s, 4, &st);
        rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(r.left, r.top), D2D1::Point2F(r.right, r.bottom)), st, &g);
        rt->FillGeometry(shape, g);
        release(g);
        release(st);
        ID2D1Layer* layer = nullptr;
        rt->CreateLayer(&layer);
        rt->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), shape), layer);
        const float w = r.right - r.left, h = r.bottom - r.top;
        auto facet = [&](float ax, float ay, float bx, float by, float cx, float cy, uint32_t c, float al) {
            ID2D1PathGeometry* p = poly({D2D1::Point2F(r.left + ax * w, r.top + ay * h), D2D1::Point2F(r.left + bx * w, r.top + by * h),
                                         D2D1::Point2F(r.left + cx * w, r.top + cy * h)});
            rt->FillGeometry(p, B(c, al));
            release(p);
        };
        facet(0.05f, 0.f, 0.32f, 0.f, 0.18f, 1.f, 0xFFFFFF, 0.45f);
        facet(0.30f, 1.f, 0.52f, 0.f, 0.60f, 1.f, 0xBFD3F2, 0.35f);
        facet(0.58f, 0.f, 0.78f, 0.f, 0.70f, 1.f, 0xFFFFFF, 0.55f);
        facet(0.80f, 1.f, 0.92f, 0.f, 1.02f, 1.f, 0xC6D6EE, 0.40f);
        facet(0.40f, 0.f, 0.47f, 0.f, 0.36f, 0.55f, 0xFFFFFF, 0.35f);
        rt->PopLayer();
        release(layer);
        if (bar) fill(D2D1::RectF(r.left, r.top, r.left + 5.f, r.bottom), kBar);
    }

    // ---- a row: the bevelled dark cell, or the selected look ----
    void row_shell(const D2D1_RECT_F& r, bool selected, bool hover, float cut = 9.f, bool darker = false) {
        if (selected) {
            ID2D1PathGeometry* p = poly({D2D1::Point2F(r.left, r.top), D2D1::Point2F(r.right, r.top), D2D1::Point2F(r.right, r.bottom - cut),
                                         D2D1::Point2F(r.right - cut, r.bottom), D2D1::Point2F(r.left, r.bottom)});
            selected_fill(p, r);
            release(p);
            return;
        }
        ID2D1PathGeometry* p = poly({D2D1::Point2F(r.left + cut, r.top), D2D1::Point2F(r.right, r.top), D2D1::Point2F(r.right, r.bottom - cut),
                                     D2D1::Point2F(r.right - cut, r.bottom), D2D1::Point2F(r.left, r.bottom), D2D1::Point2F(r.left, r.top + cut)});
        ID2D1LinearGradientBrush* g = nullptr;
        ID2D1GradientStopCollection* st = nullptr;
        D2D1_GRADIENT_STOP s[2] = { {0.f, rgb(darker ? 0x18191D : kRowA, 0.97f)}, {1.f, rgb(darker ? 0x131417 : kRowB, 0.97f)} };
        rt->CreateGradientStopCollection(s, 2, &st);
        rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(r.left, r.top), D2D1::Point2F(r.left, r.bottom)), st, &g);
        rt->FillGeometry(p, g);
        rt->DrawGeometry(p, B(hover ? 0x9EA2AE : kRowEdge, hover ? 0.9f : 0.75f), 1.f);
        release(g);
        release(st);
        release(p);
    }

    // ---- the value control: < value > ----
    void chevron(float cx, float cy, bool left, uint32_t c, float s = 1.f) {
        const float dx = 4.5f * s, dy = 7.5f * s;
        ID2D1PathGeometry* p = left ? poly({D2D1::Point2F(cx + dx, cy - dy), D2D1::Point2F(cx + dx - 2.6f * s, cy - dy),
                                             D2D1::Point2F(cx - dx, cy), D2D1::Point2F(cx + dx - 2.6f * s, cy + dy), D2D1::Point2F(cx + dx, cy + dy),
                                             D2D1::Point2F(cx - dx + 2.6f * s, cy)})
                                    : poly({D2D1::Point2F(cx - dx, cy - dy), D2D1::Point2F(cx - dx + 2.6f * s, cy - dy),
                                             D2D1::Point2F(cx + dx, cy), D2D1::Point2F(cx - dx + 2.6f * s, cy + dy), D2D1::Point2F(cx - dx, cy + dy),
                                             D2D1::Point2F(cx + dx - 2.6f * s, cy)});
        rt->FillGeometry(p, B(c));
        release(p);
    }
    void value_control(const D2D1_RECT_F& r, const std::wstring& v, bool selected, bool enabled, int item, bool sub, uint32_t vc,
                       const wchar_t* locale = nullptr) {
        const float cy = (r.top + r.bottom) / 2;
        const uint32_t ac = selected ? kDark : 0xC4C4C4;
        if (enabled) {
            chevron(r.left + 12.f, cy, true, ac);
            chevron(r.right - 12.f, cy, false, ac);
            a.hits.push_back({D2D1::RectF(r.left, r.top, r.left + 30.f, r.bottom), A_LEFT, item, sub});
            a.hits.push_back({D2D1::RectF(r.right - 30.f, r.top, r.right, r.bottom), A_RIGHT, item, sub});
            a.hits.push_back({D2D1::RectF(r.left + 30.f, r.top, r.right - 30.f, r.bottom), A_TOGGLE, item, sub});
        }
        if (text_w(v, g_f.cat) > r.right - r.left - 50.f) {   // never cut: it scrolls when the row is selected
            marquee(v, g_f.cat, r.left + 25.f, r.top, r.right - r.left - 50.f, r.bottom - r.top, vc, selected, 0);
            return;
        }
        IDWriteTextLayout* l = layout(v, g_f.cat, r.right - r.left - 50.f, r.bottom - r.top);
        if (l) {
            l->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            if (locale) l->SetLocaleName(locale, DWRITE_TEXT_RANGE{0, (UINT32)v.size()});   // its own Han shapes
            rt->DrawTextLayout(D2D1::Point2F(r.left + 25.f, r.top), l, B(vc, enabled ? 1.f : 0.6f), D2D1_DRAW_TEXT_OPTIONS_CLIP);
            l->Release();
        }
    }

    // ---- a text that never gets cut with "...": clipped with a fade at the edge, scrolled when selected (the game's marquee) ----
    void marquee(const std::wstring& s, IDWriteTextFormat* f, float x, float y, float w, float h, uint32_t c, bool scroll,
                 uint32_t fade_bg) {
        const float tw = text_w(s, f);
        float off = 0;
        if (scroll && tw > w) {
            a.animating = true;
            const double speed = 45.0, pause = 1.2, travel = (tw - w + 12.f) / speed;
            const double cycle = pause + travel + pause;
            const double ph = std::fmod(std::max(0.0, t - a.sel_t0), cycle);
            off = ph < pause ? 0.f : ph < pause + travel ? float((ph - pause) * speed) : tw - w + 12.f;
        }
        if (tw > w && rtl_text(s)) off = (tw - w) - off;   // its first word is at the right: shown first, the rest comes from the left
        (void)fade_bg;
        Fade fd = push_fade(D2D1::RectF(x, y, x + w, y + h), off > 0.5f ? 16.f : 0.f, tw - off > w + 0.5f ? 22.f : 0.f, 0.f);
        text(s, f, x - off, y, tw + 40.f, h, c);
        pop_fade(fd);
    }

    // What is drawn inside r fades out over its last pixels (an opacity mask: right over any background)
    struct Fade { ID2D1Layer* layer = nullptr; ID2D1LinearGradientBrush* brush = nullptr; bool clip = false; };
    Fade push_fade(const D2D1_RECT_F& r, float left, float right, float bottom) {
        Fade fd;
        if (left <= 0 && right <= 0 && bottom <= 0) {
            rt->PushAxisAlignedClip(r, D2D1_ANTIALIAS_MODE_ALIASED);
            fd.clip = true;
            return fd;
        }
        const bool vert = bottom > 0;
        const float len = vert ? r.bottom - r.top : r.right - r.left;
        const float a0 = vert ? 0.f : left / len, a1 = vert ? bottom / len : right / len;
        D2D1_GRADIENT_STOP s[4] = { {0.f, D2D1::ColorF(0, 0, 0, a0 > 0 ? 0.f : 1.f)}, {std::max(0.001f, a0), D2D1::ColorF(0, 0, 0, 1.f)},
                                    {std::min(0.999f, 1.f - a1), D2D1::ColorF(0, 0, 0, 1.f)}, {1.f, D2D1::ColorF(0, 0, 0, a1 > 0 ? 0.f : 1.f)} };
        ID2D1GradientStopCollection* st = nullptr;
        rt->CreateGradientStopCollection(s, 4, &st);
        rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(r.left, r.top),
                                                                          vert ? D2D1::Point2F(r.left, r.bottom) : D2D1::Point2F(r.right, r.top)),
                                      st, &fd.brush);
        release(st);
        rt->CreateLayer(&fd.layer);
        rt->PushLayer(D2D1::LayerParameters(r, nullptr, D2D1_ANTIALIAS_MODE_ALIASED, D2D1::IdentityMatrix(), 1.f, fd.brush), fd.layer);
        return fd;
    }
    void pop_fade(Fade& fd) {
        if (fd.clip) rt->PopAxisAlignedClip();
        else { rt->PopLayer(); release(fd.layer); release(fd.brush); }
    }

    // ---- a key of the key hints: a small dark keycap ----
    float keycap(float x, float cy, const std::wstring& k, bool hot) {
        const float w = std::max(22.f, text_w(k, g_f.key) + 10.f), h = 22.f;
        D2D1_RECT_F r = D2D1::RectF(x, cy - h / 2, x + w, cy + h / 2);
        ID2D1LinearGradientBrush* g = nullptr;
        ID2D1GradientStopCollection* st = nullptr;
        D2D1_GRADIENT_STOP s[2] = { {0.f, rgb(0x34353A)}, {1.f, rgb(0x1B1C1F)} };
        rt->CreateGradientStopCollection(s, 2, &st);
        rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, r.top), D2D1::Point2F(0, r.bottom)), st, &g);
        rt->FillRectangle(r, g);
        release(g);
        release(st);
        rt->DrawRectangle(D2D1::RectF(r.left + 0.5f, r.top + 0.5f, r.right - 0.5f, r.bottom - 0.5f), B(hot ? 0xFFFFFF : 0x9C9C9C), 1.f);
        text(k, g_f.key, r.left, r.top, w, h, hot ? 0xFFFFFF : 0xE2E2E2);
        return w;
    }
    // Add mods and Installed: the actions are plain words (no key glyph, the keys still work), no Game folder / Back / Launch
    bool plain_page() const { return (a.page == 0 || a.page == 1) && !a.edit && !a.crop.on; }
    float esc_hint(float x, float cy) { return plain_page() ? x : hint(x, cy, L"Esc", T(T_H_BACK), A_QUIT); }
    float game_hint(float x, float cy, bool enabled = true) { return plain_page() ? x : hint(x, cy, L"G", T(T_H_GAME), A_GAME, enabled); }
    float hint(float x, float cy, const std::wstring& k, const std::wstring& label, Action act, bool enabled = true) {
        if (plain_page()) {
            const float lw = text_w(label, g_f.footer);
            const D2D1_RECT_F hr = D2D1::RectF(x - 6.f, cy - 15.f, x + lw + 6.f, cy + 15.f);
            bool hot = false;
            if (enabled) { a.hits.push_back({hr, act}); hot = a.mouse.x >= 0 && hit_at(hr); }
            text(label, g_f.footer, x, cy - 14.f, lw + 4.f, 28.f, hot ? 0xFFFFFF : (enabled ? kBlue : kTextDim));
            return x + lw + 32.f;
        }
        const std::wstring kt = keylabel::hint_text(k);   // a letter shortcut: the label of that key on the player's layout
        const float lw = text_w(label, g_f.footer);
        const float total = std::max(22.f, text_w(kt, g_f.key) + 10.f) + 8.f + lw;
        const D2D1_RECT_F hr = D2D1::RectF(x - 4.f, cy - 15.f, x + total + 4.f, cy + 15.f);
        bool hot = false;
        if (enabled) {
            a.hits.push_back({hr, act});
            hot = a.mouse.x >= 0 && hit_at(hr);
        }
        const float kw = keycap(x, cy, kt, hot);
        text(label, g_f.footer, x + kw + 8.f, cy - 14.f, lw + 4.f, 28.f, hot ? 0xFFFFFF : (enabled ? kText : kTextDim));
        return x + total + 28.f;
    }
    bool hit_at(const D2D1_RECT_F& r) {
        const float mx = (float)a.mouse.x, my = (float)a.mouse.y;
        return mx >= r.left && mx < r.right && my >= r.top && my < r.bottom;
    }
    bool hovered(Action act) {
        for (auto& h : a.hits) if (h.a == act && hit_at(h.r)) return true;
        return false;
    }

    // ---- the page header: the tool's name, the line, minimise and close ----
    // ---- the top bar: Home, Add mods, Installed (the game's tab look); the page of the moment selected ----
    float tabs(float x) {
        const float top = 10.f, bh = 28.f;
        const TextId ids[5] = { T_TAB_HOME, T_TAB_SORT, T_TAB_INSTALLED, T_HELP, T_SUPPORT_ME };
        const int pages[5] = { 4, 0, 1, 6, 7 };
        for (int k = 0; k < 5; ++k) {
            const std::wstring s = T(ids[k]);
            const float tw = text_w(s, g_f.band), w = tw + 34.f;
            const D2D1_RECT_F r = D2D1::RectF(x, top, x + w, top + bh);
            const bool on = a.page == pages[k], hot = !on && a.mouse.x >= 0 && hit_at(r);
            if (on) {
                ID2D1PathGeometry* p = poly({D2D1::Point2F(r.left, r.top), D2D1::Point2F(r.right, r.top), D2D1::Point2F(r.right, r.bottom - 6.f),
                                             D2D1::Point2F(r.right - 6.f, r.bottom), D2D1::Point2F(r.left, r.bottom)});
                selected_fill(p, r, false);
                release(p);
            }
            text(s, g_f.band, r.left + 17.f, r.top, tw + 4.f, bh, on ? kDark : hot ? 0xFFFFFF : kTextSoft);
            if (k == 0 && !on && a.up_check.state == SuiteCheck::Available)   // a release of the suite waits on the Home
                fill(D2D1::RectF(r.right - 12.f, r.top + 5.f, r.right - 6.f, r.top + 11.f), kYellow);
            a.hits.push_back({r, A_TAB, pages[k]});
            x += w + 4.f;
        }
        return x;
    }

    // ---- the gear (top right of the Home): the page that lists the rest; on the other pages, Back in its place at the left ----
    void gear_button(const D2D1_RECT_F& r) {
        const bool hot = a.mouse.x >= 0 && hit_at(r);
        if (hot) {
            ID2D1PathGeometry* p = poly({D2D1::Point2F(r.left, r.top), D2D1::Point2F(r.right, r.top), D2D1::Point2F(r.right, r.bottom - 6.f),
                                         D2D1::Point2F(r.right - 6.f, r.bottom), D2D1::Point2F(r.left, r.bottom)});
            selected_fill(p, r, true);
            release(p);
        }
        const uint32_t gc = hot ? kDark : 0xC9CDD8;
        const float cx = (r.left + r.right) / 2 + (hot ? 2.f : 0.f), cy = (r.top + r.bottom) / 2;
        // the body: a ring (its hole open), 8 square teeth round it
        rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 5.2f, 5.2f), B(gc), 3.4f);
        for (int k = 0; k < 8; ++k) {
            rt->SetTransform(D2D1::Matrix3x2F::Rotation(k * 45.f, D2D1::Point2F(cx, cy)));
            rt->FillRectangle(D2D1::RectF(cx - 2.2f, cy - 9.8f, cx + 2.2f, cy - 5.6f), B(gc));
        }
        rt->SetTransform(D2D1::Matrix3x2F::Identity());
        const bool crash = a.crash.has_dump && !a.crash.steam_exit && a.crash.dump_age_h < 24, self = a.self_check.state == SelfCheck::Available;
        if (crash || self) fill(D2D1::RectF(r.right - 11.f, r.top + 3.f, r.right - 5.f, r.top + 9.f), crash ? kRed : kYellow);
        a.hits.push_back({r, A_MORE});
    }

    void back_button(float x) {
        const std::wstring s = T(T_H_BACK);
        const float top = 10.f, bh = 28.f, tw = text_w(s, g_f.band), w = tw + 40.f;
        const D2D1_RECT_F r = D2D1::RectF(x, top, x + w, top + bh);
        const bool hot = a.mouse.x >= 0 && hit_at(r);
        const bool rtl = language_rtl();
        const uint32_t c = hot ? 0xFFFFFF : kTextSoft;
        chevron(rtl ? r.right - 14.f : r.left + 14.f, top + bh / 2, !rtl, c, 0.75f);
        text(s, g_f.band, rtl ? r.left : r.left + 28.f, top, tw + 4.f, bh, c);
        a.hits.push_back({r, A_HBACK});
    }

    void header() {
        const float title_w = small_caps(T(T_TITLE), g_f.title, 23.f, 17.f, 36.f, 9.f, 0xFFFFFF, 1.6f);
        const float bw = 36.f, bh = 28.f, top = 10.f;
        const D2D1_RECT_F close = D2D1::RectF(a.W - 30.f - bw, top, a.W - 30.f, top + bh);
        const D2D1_RECT_F maxi = D2D1::RectF(close.left - 8.f - bw, top, close.left - 8.f, top + bh);
        const D2D1_RECT_F mini = D2D1::RectF(maxi.left - 8.f - bw, top, maxi.left - 8.f, top + bh);
        // maximised: the button restores, its glyph two squares (as Windows' own)
        const bool zoomed = a.hwnd ? IsZoomed(a.hwnd) != FALSE : a.opt.maximized;
        for (int k = 0; k < 3; ++k) {
            const D2D1_RECT_F r = k == 0 ? mini : k == 1 ? maxi : close;
            const bool hot = a.mouse.x >= 0 && hit_at(r);
            if (hot) {
                ID2D1PathGeometry* p = poly({D2D1::Point2F(r.left, r.top), D2D1::Point2F(r.right, r.top), D2D1::Point2F(r.right, r.bottom - 6.f),
                                             D2D1::Point2F(r.right - 6.f, r.bottom), D2D1::Point2F(r.left, r.bottom)});
                selected_fill(p, r, true);
                release(p);
            }
            const uint32_t gc = hot ? kDark : 0xC9CDD8;
            const float cx = (r.left + r.right) / 2 + (hot ? 2.f : 0.f), cy = (r.top + r.bottom) / 2;
            if (k == 0) line(cx - 6.5f, cy + 0.5f, cx + 6.5f, cy + 0.5f, gc, 1.f, 1.6f);
            else if (k == 1 && !zoomed) {
                rt->DrawRectangle(D2D1::RectF(cx - 5.5f, cy - 5.5f, cx + 5.5f, cy + 5.5f), B(gc), 1.6f);
            } else if (k == 1) {
                // the window's square in front, the one it goes back to behind it (only its top and right edges show)
                rt->DrawRectangle(D2D1::RectF(cx - 5.5f, cy - 3.f, cx + 3.f, cy + 5.5f), B(gc), 1.6f);
                line(cx - 3.f, cy - 3.f, cx - 3.f, cy - 5.5f, gc, 1.f, 1.6f);
                line(cx - 3.8f, cy - 5.5f, cx + 6.3f, cy - 5.5f, gc, 1.f, 1.6f);
                line(cx + 5.5f, cy - 5.5f, cx + 5.5f, cy + 3.f, gc, 1.f, 1.6f);
                line(cx + 5.5f, cy + 3.f, cx + 3.f, cy + 3.f, gc, 1.f, 1.6f);
            } else {
                line(cx - 5.5f, cy - 5.5f, cx + 5.5f, cy + 5.5f, gc, 1.f, 1.6f);
                line(cx - 5.5f, cy + 5.5f, cx + 5.5f, cy - 5.5f, gc, 1.f, 1.6f);
            }
            a.hits.push_back({r, k == 0 ? A_MIN : k == 1 ? A_MAX : A_CLOSE});
        }
        if (a.page == 4 || a.page == 0 || a.page == 1 || a.page == 6 || a.page == 7) {
            tabs(36.f + title_w + 44.f);
            gear_button(D2D1::RectF(mini.left - 8.f - bw, top, mini.left - 8.f, top + bh));
        } else {
            back_button(36.f + title_w + 36.f);   // Options, Crash report, More: Back instead of the tabs
        }
        rule(34.f, 46.f, a.W - 34.f);
    }

    // ---- the game folder strip, framed like the game's tab bar ----
    void strip() {
        if (a.page == 4 || a.page == 5 || a.page == 6 || a.page == 7) return;   // the Home, More, Help and Support me: no game folder line (the Home says when it is missing)
        if (plain_page() && !a.game_dir.empty()) return;   // Add mods, Installed: the line only when the game is not found
        const float y0 = 52.f, h = 34.f;
        float x = 40.f;
        const std::wstring lab = T(T_GAME_FOLDER);
        text(lab, g_f.strip, x, y0, 400.f, h, kBlue);
        x += text_w(lab, g_f.strip) + 14.f;
        std::wstring path = a.game_dir.empty() ? T(T_GAME_NOT_FOUND) : a.game_dir;
        uint32_t pc = a.game_dir.empty() ? kYellow : kText;
        // the right side: the state of the indexes and the key to change the folder
        const std::wstring change = T(T_CHANGE);
        const float hint_w = 22.f + 8.f + text_w(change, g_f.footer) + 8.f;
        const float hx = a.W - 40.f - hint_w;
        std::wstring state;
        uint32_t sc = kTextDim;
        if (!a.game_dir.empty()) {
            if (a.loading) state = T(T_LOADING_INDEX);
            // the Slots Loader's indexes missing: said where it matters (sorting mods: the Add mods tab once mods are dropped, the
            // Installed tab) or once the suite is installed; a game folder without the suite yet (a new player) is no fault
            else if (!a.costume_ok && (a.page == 1 || (a.page == 0 && !a.items.empty()) || a.up_check.installed > 0)) {
                state = T(T_INDEX_MISSING, {a.costume_note});
                sc = kYellow;
            }
        }
        float avail = hx - 24.f - x;
        if (!state.empty()) {
            const float sw = std::min(text_w(state, g_f.strip), avail * 0.55f);
            marquee(state, g_f.strip, hx - 24.f - sw, y0, sw, h, sc, true, 0x0D1122);
            avail -= sw + 20.f;
        }
        marquee(path, g_f.strip, x, y0, std::max(40.f, avail), h, pc, true, 0x0D1122);   // a long path scrolls, never cut
        hint(hx, y0 + h / 2, L"G", change, A_GAME);
        rule(34.f, 92.f, a.W - 34.f, 0.6f);
    }

    // ---- empty: the drop zone ----
    void drop_zone() {
        const D2D1_RECT_F r = D2D1::RectF(36.f, 112.f, a.W - 36.f, a.H - 104.f);
        fill(r, 0x0A0E1D, 0.55f);
        rt->DrawRectangle(D2D1::RectF(r.left + 0.5f, r.top + 0.5f, r.right - 0.5f, r.bottom - 0.5f), B(kLine, 0.45f), 1.f);
        for (float cx : {r.left, r.right}) for (float cy : {r.top, r.bottom}) fill(D2D1::RectF(cx - 2.f, cy - 2.f, cx + 2.f, cy + 2.f), 0xD8D8D8, 0.9f);
        // inner frame, dashed like the game's grid outlines
        const float cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2 - 30.f;
        // the drop glyph: a tray and an arrow going down into it
        const uint32_t ic = kBlue;
        line(cx, cy - 92.f, cx, cy - 52.f, ic, 1.f, 3.f);
        ID2D1PathGeometry* head = poly({D2D1::Point2F(cx - 13.f, cy - 60.f), D2D1::Point2F(cx + 13.f, cy - 60.f), D2D1::Point2F(cx, cy - 44.f)});
        rt->FillGeometry(head, B(ic));
        release(head);
        line(cx - 34.f, cy - 52.f, cx - 34.f, cy - 34.f, ic, 0.9f, 2.f);
        line(cx + 34.f, cy - 52.f, cx + 34.f, cy - 34.f, ic, 0.9f, 2.f);
        line(cx - 35.f, cy - 34.f, cx + 35.f, cy - 34.f, ic, 0.9f, 2.f);
        small_caps(T(T_DROP_HERE), g_f.drop_title, 34.f, 26.f, cx, cy - 22.f, 0xFFFFFF, 2.0f, true);
        text(T(T_DROP_SUB), g_f.drop_sub, r.left, cy + 26.f, r.right - r.left, 28.f, kTextSoft);
        text(T(T_DROP_KINDS), g_f.drop_kinds, r.left, cy + 54.f, r.right - r.left, 24.f, 0x8D92A0);
        // Browse: a row of the game, selected (the only thing to choose here)
        const float bw = 300.f, bh = 42.f;
        const D2D1_RECT_F b = D2D1::RectF(cx - bw / 2, cy + 102.f, cx + bw / 2, cy + 102.f + bh);
        row_shell(b, true, false);
        text(T(T_BROWSE), g_f.button, b.left, b.top, bw, bh, kDark);
        a.hits.push_back({b, A_BROWSE});
    }

    std::wstring category_label(const Item& it) {
        if (it.reading) return T(T_CAT_READING);
        if (it.c.cat == Category::Music)
            return T(it.c.music == Classification::Track ? T_CAT_TRACK : it.c.music == Classification::Series ? T_CAT_SERIES : T_CAT_MUSIC_MOD);
        std::wstring s = T(category_text(it.c.cat));
        if (it.c.cat == Category::Vfx && it.c.characters.empty()) return s + L" \u00B7 " + T(T_VFX_COMMON);
        if ((it.c.cat == Category::Costume || it.c.cat == Category::Colours || it.c.cat == Category::Sound || it.c.cat == Category::Vfx) && !it.c.characters.empty()) {
            if (it.c.characters.size() <= 2) {
                std::string who;
                for (auto& x : it.c.characters) who += (who.empty() ? "" : ", ") + x;
                s += L" \u00B7 " + W8(who);
            } else {
                s += L" \u00B7 " + T(T_CAT_N_CHARACTERS, {std::to_string(it.c.characters.size())});
            }
        }
        return s;
    }

    std::wstring dest_dir_of(const Item& it) {
        const std::wstring& d = (it.nsfw && !it.c.dest_dir_nsfw.empty()) ? it.c.dest_dir_nsfw : it.c.dest_dir;
        return d;
    }

    // ---- the list ----
    static constexpr float kListPart = 0.62f;   // the list's part of the width; the panel has the rest

    void list() {
        const float x0 = 36.f, x1 = 36.f + std::floor((a.W - 72.f) * kListPart);
        const float top = 126.f, bottom = a.H - 100.f;
        a.list_rect = D2D1::RectF(x0, top, x1, bottom);
        // column captions
        const float rw = x1 - x0 - 14.f;
        bool choice = false;   // a row with a choice of its own (NSFW, a series): its column, else the category's words have the room
        for (auto& it : a.items) choice = choice || (!it.reading && (it.c.cat == Category::Costume || it.c.music == Classification::Track));
        const float go_w = go_width(), go_x = x0 + rw - 6.f - go_w;
        const float cat_x = x0 + rw * 0.39f, val_x = go_x - 8.f - (choice ? std::max(100.f, rw * 0.16f) : 0.f);
        text(upper(T(T_COL_MOD)), g_f.caption, x0 + 18.f, 102.f, 200.f, 20.f, 0x8E94A6);
        text(upper(T(T_COL_CATEGORY)), g_f.caption, cat_x, 102.f, 200.f, 20.f, 0x8E94A6);
        if (choice) {
            // the column of the rows' choice: NSFW for a costume, the series for a music track
            bool costume = false, track = false;
            for (auto& it : a.items) {
                costume = costume || (!it.reading && it.c.cat == Category::Costume);
                track = track || (!it.reading && it.c.music == Classification::Track);
            }
            const std::wstring cap = track && !costume ? upper(T(T_COL_SERIES))
                                   : track ? upper(T(T_COL_NSFW)) + L" / " + upper(T(T_COL_SERIES)) : upper(T(T_COL_NSFW));
            IDWriteTextLayout* l = layout(cap, g_f.caption, go_x - 8.f - val_x, 20.f);
            if (l) { l->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER); rt->DrawTextLayout(D2D1::Point2F(val_x, 102.f), l, B(0x8E94A6)); l->Release(); }
        }
        // content height
        const float rh = 40.f, gap = 8.f, sh = 30.f, sgap = 4.f;
        float total = 0;
        for (auto& it : a.items) total += rh + gap + (item_has_sub(it) ? sh + sgap : 0.f);
        a.list_h = total;
        a.list_view = bottom - top;
        a.list_scroll = std::max(0.f, std::min(a.list_scroll, std::max(0.f, total - a.list_view)));
        rt->PushAxisAlignedClip(D2D1::RectF(x0 - 4.f, top - 2.f, x1 + 4.f, bottom), D2D1_ANTIALIAS_MODE_ALIASED);
        float y = top - a.list_scroll;
        for (int i = 0; i < (int)a.items.size(); ++i) {
            Item& it = a.items[i];
            const bool selrow = i == a.sel;
            const D2D1_RECT_F r = D2D1::RectF(x0, y, x0 + rw, y + rh);
            if (r.bottom > top - 60.f && r.top < bottom + 60.f) {
                const bool hot = !selrow && hit_at(r) && a.mouse.y >= top && a.mouse.y < bottom;
                row_shell(r, selrow, hot);
                a.hits.push_back({r, A_ROW, i, false});
                const bool unknown = !it.reading && it.c.cat == Category::Unknown;
                const uint32_t name_c = selrow ? kDark : unknown ? 0x9A9DA6 : kText;
                const uint32_t bgc = selrow ? 0xDCE7F5 : 0x1F2025;
                const bool titled = !it.reading && (it.c.music == Classification::Track || it.c.music == Classification::MusicMod) && !it.c.title.empty();
                marquee(titled ? W8(it.c.title) : it.c.name, g_f.row, x0 + 18.f, y, cat_x - x0 - 30.f, rh, name_c, selrow, bgc);
                // category
                uint32_t cc = selrow ? kBlueDeep : kBlue;
                if (it.reading) cc = selrow ? 0x5A5D66 : kTextDim;
                else if (unknown) cc = selrow ? kRedDeep : kRed;
                const std::wstring cl = category_label(it);
                marquee(cl, g_f.cat, cat_x, y, val_x - cat_x - 8.f, rh, cc, selrow, selrow ? 0xE2EAF5 : 0x1F2025);
                if (it.reading) spinner(cat_x + text_w(cl, g_f.cat) + 14.f, y + rh / 2, selrow ? kBlueDeep : kBlue);
                // NSFW value (costumes)
                if (!it.reading && it.c.cat == Category::Costume) {
                    const bool can = it.done != Item::Installed && it.done != Item::Installing;
                    value_control(D2D1::RectF(val_x, y, go_x - 8.f, y + rh), T(it.nsfw ? T_YES : T_NO), selrow, can, i, false,
                                  selrow ? kDark : (it.nsfw ? kYellow : kText));
                }
                // its series (music tracks)
                if (!it.reading && it.c.music == Classification::Track) {
                    const bool can = it.done != Item::Installed && it.done != Item::Installing;
                    value_control(D2D1::RectF(val_x, y, go_x - 8.f, y + rh), W8(series_name(it.series)), selrow, can, i, false,
                                  selrow ? kDark : (it.series.empty() ? kText : kYellow));
                }
                go_button(it, i, D2D1::RectF(go_x, y + 5.f, go_x + go_w, y + rh - 5.f), selrow, top, bottom);
            }
            y += rh;
            if (item_has_sub(it)) {
                y += sgap;
                sub_row(it, D2D1::RectF(x0 + 26.f, y, x0 + rw, y + sh), top, bottom);
                y += sh;
            }
            y += gap;
        }
        rt->PopAxisAlignedClip();
        // scroll bar, the game's thin blue bar
        if (total > a.list_view + 1.f) {
            const float bx = x1 - 3.f;
            fill(D2D1::RectF(bx, top, bx + 3.f, bottom), 0xFFFFFF, 0.08f);
            const float th = std::max(30.f, a.list_view * a.list_view / total);
            const float ty = top + (a.list_view - th) * (a.list_scroll / (total - a.list_view));
            fill(D2D1::RectF(bx, ty, bx + 3.f, ty + th), 0x1E6FD9);
        }
        vrule(x1 + 22.f, 112.f, a.H - 104.f, 0.55f);
    }

    // A mod's own button, at the end of its row: Install, Replace (already in the game folder), its progress, then Installed
    float go_width() {
        float w = 0;
        for (TextId id : {T_H_INSTALL, T_REPLACE}) w = std::max(w, text_w(T(id), g_f.cat) + 36.f);
        return std::min(170.f, std::max({116.f, w, text_w(T(T_ST_INSTALLED), g_f.cat) + 34.f}));
    }
    void go_button(const Item& it, int i, const D2D1_RECT_F& r, bool selrow, float top, float bottom) {
        const float w = r.right - r.left, h = r.bottom - r.top;
        auto centred = [&](const std::wstring& s, uint32_t c, float al = 1.f) {
            const float tw = text_w(s, g_f.cat);
            if (tw > w - 12.f) marquee(s, g_f.cat, r.left + 6.f, r.top, w - 12.f, h, c, true, 0);
            else text(s, g_f.cat, std::floor(r.left + (w - tw) / 2), r.top, tw + 2.f, h, c, al);
        };
        if (it.done == Item::Installed) {   // done: words and a tick, no longer a button
            const std::wstring s = T(T_ST_INSTALLED);
            const float tw = std::min(text_w(s, g_f.cat), w - 26.f), x = std::floor(r.left + (w - tw - 22.f) / 2);
            const uint32_t c = selrow ? kDark : kYellow;
            check_mark(x, (r.top + r.bottom) / 2, c);
            marquee(s, g_f.cat, x + 22.f, r.top, tw + 2.f, h, c, selrow, 0);
            return;
        }
        if (it.done == Item::Installing) {
            fill(r, 0x0B2A57);
            fill(D2D1::RectF(r.left, r.top, r.left + w * std::max(0.f, std::min(1.f, it.progress)), r.bottom), 0x1E6FD9);
            centred(std::to_wstring(int(std::max(0.f, it.progress) * 100.f + 0.5f)) + L" %", 0xFFFFFF);
            return;
        }
        if (!item_can_go(it)) return;
        const bool on = install_ready(a), hot = on && hit_at(r) && a.mouse.y >= top && a.mouse.y < bottom;
        ID2D1PathGeometry* p = poly({D2D1::Point2F(r.left, r.top), D2D1::Point2F(r.right, r.top), D2D1::Point2F(r.right, r.bottom - 7.f),
                                     D2D1::Point2F(r.right - 7.f, r.bottom), D2D1::Point2F(r.left, r.bottom)});
        const uint32_t base = it.exists ? 0x8A5A00 : 0x1E6FD9, lit = it.exists ? 0xB47800 : 0x3D8BF2;
        rt->FillGeometry(p, B(hot ? lit : base, on ? 1.f : 0.4f));
        if (hot) rt->DrawGeometry(p, B(0xFFFFFF, 0.8f), 1.4f);
        release(p);
        centred(T(it.exists ? T_REPLACE : T_H_INSTALL), 0xFFFFFF, on ? 1.f : 0.5f);
        if (on) a.hits.push_back({r, A_ITEM_GO, i});
    }

    void spinner(float cx, float cy, uint32_t c) {
        for (int k = 0; k < 3; ++k) {
            const float ph = float(std::fmod(t * 2.2 + k * 0.33, 1.0));
            const float al = 0.25f + 0.75f * (0.5f + 0.5f * std::sin(ph * 6.2831f));
            fill(D2D1::RectF(cx + k * 9.f, cy - 2.f, cx + k * 9.f + 4.f, cy + 2.f), c, al);
        }
    }

    void sub_row(Item& it, const D2D1_RECT_F& r, float top, float bottom) {
        if (r.bottom < top - 40.f || r.top > bottom + 40.f) return;
        // the link to its row: a short vertical tick, as the game's sub-options are indented under their row
        line(r.left - 12.f, r.top - 4.f, r.left - 12.f, r.top + 15.f, kLine, 0.45f);
        line(r.left - 12.f, r.top + 15.f, r.left - 2.f, r.top + 15.f, kLine, 0.45f);
        row_shell(r, false, false, 7.f, true);
        std::wstring s;
        uint32_t c = kTextSoft;
        const std::wstring dir = dest_dir_of(it);
        if (it.c.cat == Category::Unknown) {
            s = T(it.c.reason);
            c = 0xB9BCC4;
        } else if (it.done == Item::Installing) {
            s = it.progress >= 0 ? T(T_SUB_INSTALLING_PCT, {std::to_string(int(it.progress * 100.f + 0.5f))}) : T(T_SUB_INSTALLING);
            c = kText;
            const float w = (r.right - r.left - 20.f) * std::max(0.f, std::min(1.f, it.progress));
            fill(D2D1::RectF(r.left + 10.f, r.bottom - 4.f, r.right - 10.f, r.bottom - 2.f), 0xFFFFFF, 0.08f);
            fill(D2D1::RectF(r.left + 10.f, r.bottom - 4.f, r.left + 10.f + w, r.bottom - 2.f), 0x1E6FD9);
        } else if (it.done == Item::Installed) {
            s = T(T_SUB_INSTALLED, {to_utf8(it.placed_to)});
            c = kYellow;
        } else if (it.done == Item::Failed) {
            s = T(T_SUB_ERROR, {tr(it.error)});
            c = kRed;
        } else if (it.exists) {
            s = it.done == Item::Skipped ? T(T_SUB_SKIPPED, {to_utf8(dir)}) : T(T_SUB_EXISTS, {to_utf8(dir)});
            c = it.done == Item::Skipped ? 0xA4A7B0 : 0xE9C46A;
        }
        const float tw = r.right - r.left - 26.f;
        marquee(s, g_f.sub, r.left + 14.f, r.top, tw, r.bottom - r.top, c, false, 0x161719);
    }

    // ---- a mod's picture: asked for once (the picture thread answers; --shot reads it in line), its bitmap made for this target ----
    int picture_side(int base) {
        float dx = 96.f, dy = 96.f;
        rt->GetDpi(&dx, &dy);
        return dx > 100.f ? base * 3 / 2 : base;   // a scaled-up screen: more pixels in the same place
    }
    Pic& picture(const std::wstring& path, uint64_t stamp, int side) {
        const std::wstring key = std::to_wstring(side) + L"|" + std::to_wstring(stamp) + L"|" + path;
        auto it = a.pics.find(key);
        if (it == a.pics.end()) {
            Pic p;
            if (a.pic_thread) {
                a.pic_thread->want(key, path, side, t);
            } else {
                ModPicture m;
                if (a.shot_loader && a.shot_loader->load(path, side, m)) {
                    p.state = Pic::Ready;
                    p.w = m.w;
                    p.h = m.h;
                    p.px = std::move(m.bgra);
                } else {
                    p.state = Pic::None;
                }
            }
            it = a.pics.emplace(key, std::move(p)).first;
        }
        Pic& p = it->second;
        if (p.state == Pic::Ready && (!p.bmp || p.owner != rt)) {
            release(p.bmp);
            if (p.px.empty()) {
                // its pixels went into a bitmap of a target that is gone: read again (from the small picture kept on disk)
                p.state = a.pic_thread ? Pic::Loading : Pic::None;
                if (a.pic_thread) a.pic_thread->want(key, path, side, t);
            } else {
                rt->CreateBitmap(D2D1::SizeU((UINT32)p.w, (UINT32)p.h), p.px.data(), (UINT32)p.w * 4,
                                 D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE)), &p.bmp);
                p.owner = rt;
                if (a.pic_thread && p.bmp) std::vector<uint8_t>().swap(p.px);
            }
        }
        if (p.state == Pic::Loading) a.animating = true;
        return p;
    }
    // The picture fills the shape (r: its box). What does not fit is cut, more at the bottom than at the top (where a head is).
    void fill_picture(ID2D1Geometry* shape, const D2D1_RECT_F& r, ID2D1Bitmap* b) {
        const D2D1_SIZE_F s = b->GetSize();
        const float w = r.right - r.left, h = r.bottom - r.top;
        const float k = std::max(w / s.width, h / s.height);
        const float dx = r.left - (s.width * k - w) * 0.5f, dy = r.top - (s.height * k - h) * 0.25f;
        ID2D1BitmapBrush* bb = nullptr;
        rt->CreateBitmapBrush(b, D2D1::BitmapBrushProperties(D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR),
                              D2D1::BrushProperties(1.f, D2D1::Matrix3x2F::Scale(k, k) * D2D1::Matrix3x2F::Translation(dx, dy)), &bb);
        if (bb) rt->FillGeometry(shape, bb);
        release(bb);
    }
    // No picture: a small frame with a hill, faint (no word: the same in every language); being read: the three dots
    void no_picture(const D2D1_RECT_F& r, bool loading) {
        const float cx = std::floor((r.left + r.right) / 2), cy = std::floor((r.top + r.bottom) / 2);
        if (loading) { spinner(cx - 11.f, cy, 0xC8CCD8); return; }
        rt->DrawRectangle(D2D1::RectF(cx - 15.5f, cy - 11.5f, cx + 15.5f, cy + 11.5f), B(0xFFFFFF, 0.20f), 1.f);
        ID2D1PathGeometry* hill = poly({D2D1::Point2F(cx - 12.f, cy + 8.f), D2D1::Point2F(cx - 4.f, cy - 2.f), D2D1::Point2F(cx + 1.f, cy + 3.f),
                                        D2D1::Point2F(cx + 5.f, cy - 1.f), D2D1::Point2F(cx + 12.f, cy + 8.f)});
        rt->FillGeometry(hill, B(0xFFFFFF, 0.16f));
        release(hill);
        fill(D2D1::RectF(cx + 6.f, cy - 8.f, cx + 10.f, cy - 4.f), 0xFFFFFF, 0.18f);
    }
    // A series' logo as the Music Player shows it: the picture's centre square (zone: a square of the bitmap instead), in a disc
    // with its white ring
    void disc(float cx, float cy, float r, ID2D1Bitmap* b, bool loading, float ring = 2.f, const D2D1_RECT_F* zone = nullptr) {
        ID2D1EllipseGeometry* e = nullptr;
        g_d2d->CreateEllipseGeometry(D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), &e);
        if (!e) return;
        rt->FillGeometry(e, B(0x131418));
        if (b) {
            const D2D1_SIZE_F s = b->GetSize();
            D2D1_RECT_F z = zone ? *zone : D2D1::RectF((s.width - std::min(s.width, s.height)) / 2, (s.height - std::min(s.width, s.height)) / 2,
                                                         (s.width + std::min(s.width, s.height)) / 2, (s.height + std::min(s.width, s.height)) / 2);
            const float k = 2 * r / std::max(1.f, z.right - z.left);
            ID2D1BitmapBrush* bb = nullptr;
            rt->CreateBitmapBrush(b, D2D1::BitmapBrushProperties(D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR),
                                  D2D1::BrushProperties(1.f, D2D1::Matrix3x2F::Scale(k, k) *
                                                                 D2D1::Matrix3x2F::Translation(cx - r - z.left * k, cy - r - z.top * k)), &bb);
            if (bb) rt->FillGeometry(e, bb);
            release(bb);
        } else if (loading) {
            spinner(cx - 11.f, cy, 0xC8CCD8);
        }
        release(e);
        if (ring > 0) {
            rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r + ring / 2, r + ring / 2), B(0xFFFFFF), ring);
            rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r + ring + 0.5f, r + ring + 0.5f), B(0x000000, 0.35f), 1.f);
        }
    }
    std::wstring logo_of(const MusicSeries& s) { return s.logo.empty() ? music_default_logo_file() : s.logo; }

    // The remove control of a card / a row: a small round button (the pointer on it turns it red), there while the pointer is on the
    // item or the keyboard's cursor is (a click removes at once: the bar below offers the Undo)
    void remove_button(float bx, float by, int item) {
        const D2D1_RECT_F hb = D2D1::RectF(bx - 15.f, by - 15.f, bx + 15.f, by + 15.f);
        const bool bh = a.mouse.x >= 0 && hit_at(hb);
        rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(bx, by), 12.f, 12.f), B(bh ? 0xD9382E : 0x0B0D14, bh ? 1.f : 0.72f));
        rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(bx, by), 12.f, 12.f), B(0xFFFFFF, bh ? 0.9f : 0.45f), 1.f);
        line(bx - 4.f, by - 4.f, bx + 4.f, by + 4.f, 0xFFFFFF, 1.f, 1.7f);
        line(bx - 4.f, by + 4.f, bx + 4.f, by - 4.f, 0xFFFFFF, 1.f, 1.7f);
        a.hits.push_back({hb, A_DEL, item});
    }

    // ---- the Installed page's Music: the series, each with its disc, its tracks under it ----
    void music_panel(const InstPanel& ip, float py, float y0, float bottom) {
        const auto rows = music_rows(a);
        const int side = picture_side(128);
        for (int i = 0; i < (int)rows.size(); ++i) {
            const MRow& mr = rows[i];
            const MusicSeries& s = a.music[mr.s];
            const float y = py + mr.y;
            const float extra = mr.t < 0 && s.tracks.empty() ? 6.f + kEmptyH : 0.f;
            if (y + mr.h + extra < y0 - 4.f || y > bottom) continue;
            const bool cursor = a.inst_grid && i == a.inst_sel;
            const std::wstring mpath = a.inst_multi.empty() ? std::wstring() : item_path(a, Grid(), i);
            const bool sel = cursor || in_multi(a, mpath);
            // the right end of a row: the remove control (shown on the pointer / the cursor); what is written ends before it
            const float rend = 34.f;
            const bool removable = mr.t >= 0 || !s.folder.empty();   // the default series stays
            const bool show_del = removable && (cursor || (a.mouse.x >= 0 && hit_at(D2D1::RectF(ip.lx, std::max(y, y0), ip.gx1, std::min(y + mr.h, bottom)))))
                                  && y >= y0 - 1.f && y + mr.h <= bottom + 1.f;
            if (mr.t < 0) {
                const D2D1_RECT_F r = D2D1::RectF(ip.lx, y, ip.gx1, y + mr.h);
                const D2D1_RECT_F vis = D2D1::RectF(r.left, std::max(r.top, y0), r.right, std::min(r.bottom, bottom));
                a.hits.push_back({vis, A_CELL, i});
                row_shell(r, sel, !sel && a.mouse.x >= 0 && hit_at(vis));
                if (show_del) remove_button(r.right - 22.f, y + mr.h / 2, i);
                const float dr = 22.f, dcx = r.left + 18.f + dr, dcy = y + mr.h / 2;
                const std::wstring logo = logo_of(s);
                Pic& p = picture(logo, s.logo_stamp, side);
                disc(dcx, dcy, dr, p.bmp, p.state == Pic::Loading);
                const std::wstring n = s.tracks.size() == 1 ? T(T_I_TRACKS_1) : T(T_I_TRACKS, {std::to_string(s.tracks.size())});
                const float nw = text_w(n, g_f.cat);
                const float tx = dcx + dr + 16.f, tw = r.right - rend - 18.f - nw - 20.f - tx;
                marquee(W8(series_name(s.folder)), g_f.row, tx, y + 7.f, tw, 26.f, sel ? kDark : kText, sel, 0);
                const std::wstring sub = s.folder.empty() ? T(T_I_DEFAULT_SERIES)
                                       : s.logo.empty() ? T(T_I_NO_LOGO) : T(T_I_LOGO, {to_utf8(s.logo.substr(s.logo.find_last_of(L'\\') + 1))});
                marquee(sub, g_f.sub, tx, y + 33.f, tw, 22.f, sel ? 0x4A4E58 : 0x9A9EAA, sel, 0);
                text(n, g_f.cat, r.right - rend - 18.f - nw, y, nw + 4.f, mr.h, sel ? kBlueDeep : s.tracks.empty() ? kTextDim : kBlue);
                if (s.tracks.empty()) marquee(T(T_I_NO_TRACK), g_f.sub, r.left + 44.f, y + mr.h + 6.f, r.right - r.left - 44.f, kEmptyH, kTextDim, true, 0);
            } else {
                const MusicTrack& t = s.tracks[mr.t];
                const D2D1_RECT_F r = D2D1::RectF(ip.lx + 30.f, y, ip.gx1, y + mr.h);
                const D2D1_RECT_F vis = D2D1::RectF(r.left, std::max(r.top, y0), r.right, std::min(r.bottom, bottom));
                // the link to its series, as the sub-rows of the To install list
                line(r.left - 14.f, y - 4.f, r.left - 14.f, y + mr.h / 2, kLine, 0.35f);
                line(r.left - 14.f, y + mr.h / 2, r.left - 3.f, y + mr.h / 2, kLine, 0.35f);
                a.hits.push_back({vis, A_CELL, i});
                row_shell(r, sel, !sel && a.mouse.x >= 0 && hit_at(vis), 7.f, true);
                if (show_del) remove_button(r.right - 22.f, y + mr.h / 2, i);
                char num[8];
                snprintf(num, sizeof num, "%02d", mr.t + 1);
                text(W8(num), g_f.cat, r.left + 14.f, y, 30.f, mr.h, sel ? kBlueDeep : 0x7D8292);
                // the track's title (its file name); at the right its kind, or, under the cursor, its series to change (< >)
                const bool control = cursor && !t.mod && a.music.size() > 1;
                const size_t dot = t.file.find_last_of(L'.');
                const std::wstring title = W8(t.title.title);   // as the game shows it; its file is said in the footer on focus
                const std::wstring tag = t.mod ? T(T_CAT_MUSIC_MOD) : upper(t.file.substr(dot + 1));
                const float vw = control ? std::min(260.f, (r.right - r.left) * 0.40f) : text_w(tag, g_f.cat) + 36.f, vx = r.right - rend - vw;
                marquee(title, g_f.sub, r.left + 46.f, y, vx - r.left - 58.f, mr.h, sel ? kDark : kText, sel, 0);
                if (!control) {
                    text(tag, g_f.cat, vx + 18.f, y, vw - 18.f, mr.h, sel ? 0x4A4E58 : 0x7D8292);
                } else {
                    const size_t h0 = a.hits.size();
                    value_control(D2D1::RectF(vx, y, r.right - rend, y + mr.h), W8(series_name(s.folder)), sel, a.music.size() > 1, i, false,
                                  sel ? kDark : kTextSoft);
                    for (size_t k = h0; k < a.hits.size(); ++k) {   // the music panel's own arrows (outside the list's rows)
                        a.hits[k].a = a.hits[k].a == A_LEFT ? A_MLEFT : A_MRIGHT;
                        a.hits[k].r.top = std::max(a.hits[k].r.top, y0);
                        a.hits[k].r.bottom = std::min(a.hits[k].r.bottom, bottom);
                    }
                }
            }
        }
    }

    // A mod's cell: its picture, its name under it (scrolled when the cursor is on it), in the rows' shell
    void cell(const D2D1_RECT_F& r, float pic_h, const std::wstring& name, Pic& p, bool sel, bool hot) {
        row_shell(r, sel, hot);
        const float cut = 9.f;
        // selected: the light shell shows around the picture, its blue bar at the left
        const D2D1_RECT_F pr = sel ? D2D1::RectF(r.left + 9.f, r.top + 4.f, r.right - 4.f, r.top + pic_h)
                                   : D2D1::RectF(r.left + 1.f, r.top + 1.f, r.right - 1.f, r.top + pic_h);
        ID2D1PathGeometry* shape = sel ? poly({D2D1::Point2F(pr.left, pr.top), D2D1::Point2F(pr.right, pr.top), D2D1::Point2F(pr.right, pr.bottom),
                                               D2D1::Point2F(pr.left, pr.bottom)})
                                       : poly({D2D1::Point2F(pr.left + cut, pr.top), D2D1::Point2F(pr.right, pr.top),
                                               D2D1::Point2F(pr.right, pr.bottom), D2D1::Point2F(pr.left, pr.bottom),
                                               D2D1::Point2F(pr.left, pr.top + cut)});
        rt->FillGeometry(shape, B(0x131418));
        if (p.bmp) fill_picture(shape, pr, p.bmp);
        else no_picture(pr, p.state == Pic::Loading);
        release(shape);
        if (!sel) line(r.left + 1.f, r.top + pic_h + 0.5f, r.right - 1.f, r.top + pic_h + 0.5f, 0xFFFFFF, 0.10f);
        const float nx = r.left + (sel ? 14.f : 11.f), nw = r.right - 10.f - nx, nh = r.bottom - r.top - pic_h;
        // the name at full size: on two lines when it needs them; longer still, one line that scrolls while the card is hovered or chosen
        IDWriteTextLayout* wl = layout(name, g_f.sub_wrap, nw, 1000.f);
        DWRITE_TEXT_METRICS tm{};
        if (wl) wl->GetMetrics(&tm);
        if (wl && tm.lineCount <= 2) {
            rt->DrawTextLayout(D2D1::Point2F(nx, r.top + pic_h + std::max(0.f, (nh - tm.height) / 2)), wl, B(sel ? kDark : kText),
                               D2D1_DRAW_TEXT_OPTIONS_CLIP);
            wl->Release();
        } else {
            if (wl) wl->Release();
            marquee(name, g_f.sub, nx, r.top + pic_h, nw, nh, sel ? kDark : kText, sel || hot, 0);
        }
    }

    // A costume whose outfits are hidden in the game, at a glance: a band over the top of its picture (the struck eye, "Hidden in the
    // game", or how many of its outfits are), its picture dimmed when they all are. The card's top right stays for the remove control.
    void hidden_band(const D2D1_RECT_F& card, float pic_h, const InstEntry& e, bool sel, bool scroll) {
        const int n = hidden_count(a, e), all = (int)e.outs.size();
        if (!n) return;
        if (n == all) {   // the picture dimmed, in its own shape (cell's)
            const float cut = 9.f;
            const D2D1_RECT_F pr = sel ? D2D1::RectF(card.left + 9.f, card.top + 4.f, card.right - 4.f, card.top + pic_h)
                                       : D2D1::RectF(card.left + 1.f, card.top + 1.f, card.right - 1.f, card.top + pic_h);
            ID2D1PathGeometry* shape = sel ? poly({D2D1::Point2F(pr.left, pr.top), D2D1::Point2F(pr.right, pr.top), D2D1::Point2F(pr.right, pr.bottom),
                                                   D2D1::Point2F(pr.left, pr.bottom)})
                                           : poly({D2D1::Point2F(pr.left + cut, pr.top), D2D1::Point2F(pr.right, pr.top), D2D1::Point2F(pr.right, pr.bottom),
                                                   D2D1::Point2F(pr.left, pr.bottom), D2D1::Point2F(pr.left, pr.top + cut)});
            rt->FillGeometry(shape, B(0x05070E, 0.55f));
            release(shape);
        }
        const std::wstring s = n == all ? T(T_I_HIDDEN_ALL) : T(T_I_HIDDEN_SOME, {std::to_string(n), std::to_string(all)});
        const D2D1_RECT_F br = D2D1::RectF(card.left + (sel ? 13.f : 9.f), card.top + 9.f, card.right - 44.f, card.top + 35.f);
        if (br.right - br.left < 60.f) return;
        fill(br, 0x000000, 0.80f);
        ctx_icon(2, br.left + 15.f, (br.top + br.bottom) / 2, kYellow);
        marquee(s, g_f.sub, br.left + 30.f, br.top, br.right - br.left - 36.f, br.bottom - br.top, kYellow, scroll, 0);
    }

    // The costume's outfits under its card (card: the whole cell, its rows at the bottom): a row each, linked to the card as the
    // music's tracks to their series: the eye (struck when hidden), the outfit's name (scrolled on the cursor or the pointer), Shown /
    // Hidden at the right. The cursor's row has the selected look; a click on a row switches it. No outfit in costume_slots.ini
    // yet: one line saying the switch comes after the game's next start (e.later; an add-on: nothing). free_right: how far right
    // the rows may reach (the grid's edge for the last card of its line, else the card's own edge): the card under the cursor or
    // the pointer (its rows included) widens its rows into that free space as far as its longest name needs, so a bundle's
    // outfits that start alike read apart without scrolling; the grid does not move.
    void outfit_rows(const D2D1_RECT_F& r, const Grid& grid, int cell_i, const InstGroup& g, const InstEntry& e, bool cursor, bool over,
                     float free_right, float y0, float bottom) {
        const float top = r.top + grid.pic_h + kNameH + kStripTop, lx = r.left + 14.f;
        const int rows = (int)e.outs.size();
        if (!rows && !e.later) return;
        std::vector<std::wstring> names, values;
        float need = 0;
        if (rows)
            for (int k = 0; k < rows; ++k) {
                const ShowEntry& s = a.show[e.outs[k]];
                names.push_back(W8(outfit_name(g, s)));
                values.push_back(T(out_shown(a, e.outs[k]) ? T_I_V_SHOWN : T_I_V_HIDDEN));
                need = std::max(need, 38.f + text_w(names.back(), g_f.sub) + 10.f + text_w(values.back(), g_f.cat) + 14.f);
            }
        else need = text_w(T(T_I_SHOW_LATER), g_f.sub) + 20.f;
        float right = r.right;
        const float wide = std::min(free_right, std::max(r.right, lx + need));
        if (wide > r.right + 1.f) {
            const D2D1_RECT_F area = D2D1::RectF(lx, std::max(top, y0), wide, std::min(top + std::max(1, rows) * (kOutH + kOutGap), bottom));
            if (cursor || over || (a.mouse.x >= 0 && area.bottom > area.top && hit_at(area))) right = wide;
        }
        if (!rows) {
            if (top + kOutH >= y0 - 4.f && top <= bottom)
                marquee(T(T_I_SHOW_LATER), g_f.sub, r.left + 8.f, top, right - r.left - 14.f, kOutH, kTextDim, cursor || over, 0);
            return;
        }
        const int cur = cursor ? (a.out_cell == cell_i ? std::max(0, std::min(a.out_row, rows - 1)) : 0) : -1;
        const float last_mid = top + float(rows - 1) * (kOutH + kOutGap) + kOutH / 2;
        line(r.left + 5.5f, top - kStripTop, r.left + 5.5f, last_mid, kLine, 0.35f);
        for (int k = 0; k < rows; ++k) {
            const bool shown = out_shown(a, e.outs[k]);
            const float y = top + k * (kOutH + kOutGap), mid = y + kOutH / 2;
            if (y + kOutH < y0 - 4.f || y > bottom) continue;
            const D2D1_RECT_F rr = D2D1::RectF(lx, y, right, y + kOutH);
            const D2D1_RECT_F vis = D2D1::RectF(rr.left, std::max(rr.top, y0), rr.right, std::min(rr.bottom, bottom));
            const bool on = k == cur, hot = !on && a.mouse.x >= 0 && hit_at(vis);
            line(r.left + 5.5f, mid, rr.left - 3.f, mid, kLine, 0.35f);
            row_shell(rr, on, hot, 6.f, true);
            const uint32_t vc = on ? (shown ? kBlueDeep : 0x8A5A00) : (shown ? kTextSoft : kYellow);
            ctx_icon(shown ? 1 : 2, rr.left + (on ? 21.f : 17.f), mid, vc);
            const std::wstring& v = values[k];
            const float vw = text_w(v, g_f.cat), vx = rr.right - 10.f - vw, nx = rr.left + (on ? 38.f : 34.f);
            text(v, g_f.cat, vx, y, vw + 4.f, kOutH, vc);
            marquee(names[k], g_f.sub, nx, y, std::max(10.f, vx - 10.f - nx), kOutH, on ? kDark : shown ? kText : kTextDim, on || hot, 0);
            Hit h{vis, A_SHOW, cell_i};
            h.row = k;
            a.hits.push_back(h);
        }
    }

    // The band with a panel's name
    void panel_band(float px, float pr, float top, const std::wstring& s) {
        const float bh = 28.f;
        ID2D1PathGeometry* p = poly({D2D1::Point2F(px + 9.f, top), D2D1::Point2F(pr - 2.f, top), D2D1::Point2F(pr - 11.f, top + bh),
                                     D2D1::Point2F(px, top + bh)});
        ID2D1LinearGradientBrush* g = nullptr;
        ID2D1GradientStopCollection* st = nullptr;
        D2D1_GRADIENT_STOP gs[2] = { {0.f, rgb(0x9AA2C4, 0.50f)}, {1.f, rgb(0x6A7398, 0.30f)} };
        rt->CreateGradientStopCollection(gs, 2, &st);
        rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(px, top), D2D1::Point2F(pr, top)), st, &g);
        rt->FillGeometry(p, g);
        line(px + 9.f, top + 0.5f, pr - 2.f, top + 0.5f, 0xFFFFFF, 0.28f);
        release(g);
        release(st);
        release(p);
        text(s, g_f.band, px + 16.f, top, pr - px - 30.f, bh, 0xEDEDED);
    }

    // An update on its way, as its row and the footer say it: the download's percentage, then the install
    std::wstring progress_text() {
        return a.up_progress.step.load() == sf6up::Progress::Download ? T(T_UP_DOWNLOADING, {std::to_string(a.up_progress.percent())})
                                                                     : T(T_SUB_INSTALLING);
    }

    // ---- the Options page: the game's value rows (the label at the left, < value > at the right) ----
    void options() {
        const float x0 = 36.f, rw = std::min(a.W - 72.f, 860.f), rh = 40.f, top = 112.f, bottom = a.H - 100.f;
        const float vw = std::min(330.f, rw * 0.45f);
        a.list_rect = D2D1::RectF(x0, top, x0 + rw, bottom);
        a.opt_view = bottom - top;
        a.opt_scroll = std::max(0.f, std::min(a.opt_scroll, std::max(0.f, a.opt_h - a.opt_view)));
        rt->PushAxisAlignedClip(D2D1::RectF(x0 - 4.f, top - 2.f, x0 + rw + 4.f, bottom), D2D1_ANTIALIAS_MODE_ALIASED);
        const size_t hits0 = a.hits.size();
        float y = top - a.opt_scroll;
        {   // the language
            const bool sel = a.opt_sel == 0;
            const D2D1_RECT_F r = D2D1::RectF(x0, y, x0 + rw, y + rh);
            row_shell(r, sel, !sel && a.mouse.x >= 0 && hit_at(r));
            a.hits.push_back({r, A_ROW, 0, false});
            marquee(T(T_O_LANGUAGE), g_f.row, x0 + 18.f, y, rw - vw - 36.f, rh, sel ? kDark : kText, sel, 0);
            const int i = language_index();
            value_control(D2D1::RectF(r.right - 6.f - vw, y, r.right - 6.f, y + rh), from_utf8(kLangNames[i]), sel, true, 0, false,
                          sel ? kDark : kText, kLangLocales[i]);
            y += rh + 6.f;
        }
        // The two update rows: choices < On / Off > (Wael 17/12), each its own switch (suite_update.hpp). On: what the last look-up
        // found; Off: Off. F acts on the selected one (on a row turned off: turns it on). The suite's row has no arrows where the
        // suite is not installed (no switch there). installing: that row's update is on its way (the download's percentage, a thin
        // bar as under a mod being copied)
        auto status_row = [&](int row, const std::wstring& label, std::wstring v, uint32_t idle, bool installing, bool looking, bool arrows) {
            const bool sel = a.opt_sel == row;
            const D2D1_RECT_F r = D2D1::RectF(x0, y, x0 + rw, y + rh);
            row_shell(r, sel, !sel && a.mouse.x >= 0 && hit_at(r));
            a.hits.push_back({r, A_ROW, row, false});
            marquee(label, g_f.row, x0 + 18.f, y, rw - vw - 36.f, rh, sel ? kDark : kText, sel, 0);
            if (arrows) {   // as value_control's
                const D2D1_RECT_F vr = D2D1::RectF(r.right - 6.f - vw, y, r.right - 6.f, y + rh);
                const float cy = y + rh / 2;
                const uint32_t ac = sel ? kDark : 0xC4C4C4;
                chevron(vr.left + 12.f, cy, true, ac);
                chevron(vr.right - 12.f, cy, false, ac);
                a.hits.push_back({D2D1::RectF(vr.left, vr.top, vr.left + 30.f, vr.bottom), A_LEFT, row, false});
                a.hits.push_back({D2D1::RectF(vr.right - 30.f, vr.top, vr.right, vr.bottom), A_RIGHT, row, false});
                a.hits.push_back({D2D1::RectF(vr.left + 30.f, vr.top, vr.right - 30.f, vr.bottom), A_TOGGLE, row, false});
            }
            uint32_t vc = sel ? kDark : idle;
            if (installing) v = progress_text();
            else if (looking) v = T(T_UP_CHECKING);
            if (installing || looking) vc = sel ? kDark : kText;
            const float vx = r.right - 6.f - vw + 25.f, vtw = vw - 50.f;
            if (IDWriteTextLayout* l = layout(v, g_f.cat, vtw, rh)) {
                l->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                DWRITE_TEXT_METRICS m{};
                l->GetMetrics(&m);
                rt->DrawTextLayout(D2D1::Point2F(vx, y), l, B(vc), D2D1_DRAW_TEXT_OPTIONS_CLIP);
                l->Release();
                if (installing || looking) {
                    const bool rtl = rtl_text(v);
                    spinner(rtl ? vx + (vtw - m.width) / 2 - 34.f : vx + (vtw + m.width) / 2 + 12.f, y + rh / 2, vc);
                    a.animating = true;
                }
            }
            if (installing) {
                const int step = a.up_progress.step.load();
                const float f = step == sf6up::Progress::Download ? a.up_progress.percent() / 100.f : step == sf6up::Progress::Install ? 1.f : 0.f;
                fill(D2D1::RectF(r.left + 10.f, r.bottom - 4.f, r.right - 10.f, r.bottom - 2.f), sel ? 0x000000 : 0xFFFFFF, sel ? 0.18f : 0.08f);
                fill(D2D1::RectF(r.left + 10.f, r.bottom - 4.f, r.left + 10.f + (r.right - r.left - 20.f) * f, r.bottom - 2.f), 0x1E6FD9);
            }
            y += rh + 6.f;
        };
        {   // the sorter's own updates
            const SelfCheck& me = a.self_check;
            std::wstring v;
            uint32_t vc = kText;
            switch (me.state) {
                case SelfCheck::Unknown: v = W8(std::string(kSorterVersion)); break;
                case SelfCheck::Off: v = T(T_UP_OFF); break;
                case SelfCheck::Failed: v = T(T_UP_FAILED); break;
                case SelfCheck::Current: v = T(T_UP_CURRENT, {me.current}); break;
                case SelfCheck::Available: v = T(T_UP_AVAILABLE, {me.latest}); vc = kYellow; break;
            }
            const bool off = self_shows_off(a);
            if (off) { v = T(T_UP_OFF); vc = kTextDim; }
            status_row(OPT_SELF, T(T_O_SELF_UPDATES), v, vc, a.up_busy == 2 && a.up_self, a.up_busy == 1 && !off, !!a.updater);
        }
        // SF6 Mod Suite's own updates
        const SuiteCheck& c = a.up_check;
        {
            std::wstring v;
            uint32_t vc = kText;
            switch (c.state) {
                case SuiteCheck::NoGame: v = L"\u2014"; break;
                case SuiteCheck::Off: v = T(T_UP_OFF); break;
                case SuiteCheck::NotInstalled: v = T(T_UP_NOT_INSTALLED); break;
                case SuiteCheck::Failed: v = T(T_UP_FAILED); break;
                // packages older than 1.32.0 report nothing and are never offered: "up to date" would be a guess
                case SuiteCheck::Current: {
                    const size_t gone = c.manager ? 0 : suite_missing(c).size();
                    v = c.unversioned > 0 ? T(T_UP_BY_HAND) : gone ? T(T_HOME_MISSING, {std::to_string(gone)}) : T(T_UP_CURRENT, {c.latest});
                    if (gone && !c.unversioned) vc = kYellow;
                    break;
                }
                case SuiteCheck::Available: v = T(T_UP_AVAILABLE, {c.latest}); vc = kYellow; break;
            }
            const bool off = suite_shows_off(a);
            if (off) { v = T(T_UP_OFF); vc = kTextDim; }
            status_row(OPT_SUITE, T(T_O_UPDATES), v, vc, a.up_busy == 2 && !a.up_self, a.up_busy == 1 && !a.game_dir.empty() && !off,
                       suite_switchable(a) && a.updater);
        }
        {   // Start with Windows: a choice (arrows)
            const bool sel = a.opt_sel == OPT_STARTUP;
            const D2D1_RECT_F r = D2D1::RectF(x0, y, x0 + rw, y + rh);
            row_shell(r, sel, !sel && a.mouse.x >= 0 && hit_at(r));
            a.hits.push_back({r, A_ROW, OPT_STARTUP, false});
            marquee(T(T_O_STARTUP), g_f.row, x0 + 18.f, y, rw - vw - 36.f, rh, sel ? kDark : kText, sel, 0);
            value_control(D2D1::RectF(r.right - 6.f - vw, y, r.right - 6.f, y + rh), T(a.startup_on ? T_V_ON : T_V_OFF), sel, true,
                          OPT_STARTUP, false, sel ? kDark : a.startup_on ? kText : kTextDim);
            y += rh + 6.f;
        }
        {   // keep the installed mods only in the game's pak: a choice (arrows), the muted line under it
            const bool sel = a.opt_sel == OPT_KEEPPAK;
            const D2D1_RECT_F r = D2D1::RectF(x0, y, x0 + rw, y + rh);
            row_shell(r, sel, !sel && a.mouse.x >= 0 && hit_at(r));
            a.hits.push_back({r, A_ROW, OPT_KEEPPAK, false});
            marquee(T(T_O_KEEPPAK), g_f.row, x0 + 18.f, y, rw - vw - 36.f, rh, sel ? kDark : kText, sel, 0);
            value_control(D2D1::RectF(r.right - 6.f - vw, y, r.right - 6.f, y + rh), T(a.keep_pak ? T_V_ON : T_V_OFF), sel, true,
                          OPT_KEEPPAK, false, sel ? kDark : a.keep_pak ? kText : kTextDim);
            y += rh + 2.f;
            const std::wstring hint = T(T_NOTE_KEEPPAK);
            const float hh = std::max(21.f, text_h(hint, g_f.value_wrap, rw - 36.f));
            text(hint, g_f.value_wrap, x0 + 18.f, y, rw - 36.f, hh + 4.f, kTextSoft);
            y += hh + 10.f;
        }
        {   // the same for the mods already in the folders: an action (F), the muted line under it
            status_row(OPT_KEEPEXIST, T(T_O_KEEPEXIST), T(T_V_KEEPEXIST), a.game_dir.empty() ? kTextDim : kText, false, false, false);
            y -= 4.f;
            const std::wstring hint = T(T_NOTE_KEEPEXIST);
            const float hh = std::max(21.f, text_h(hint, g_f.value_wrap, rw - 36.f));
            text(hint, g_f.value_wrap, x0 + 18.f, y, rw - 36.f, hh + 4.f, kTextSoft);
            y += hh + 10.f;
        }
        // Remove from this PC: an action (F), or nothing to remove
        status_row(OPT_REMOVE, T(T_O_REMOVE), T(pc_any() ? T_V_REMOVE : T_V_NOTHING_PC), pc_any() ? kText : kTextDim, false, false, false);
        y += 6.f;
        // Support the project: one muted line, then one action row per link (F opens it)
        {
            const std::wstring intro = T(T_O_SUPPORT);
            const float hh = std::max(21.f, text_h(intro, g_f.value_wrap, rw - 36.f));
            text(intro, g_f.value_wrap, x0 + 18.f, y, rw - 36.f, hh + 4.f, kTextSoft);
            y += hh + 10.f;
            for (int i = 0; const SupportLink* l = support_link(i); ++i)
                status_row(OPT_SUPPORT + i, l->name, T(T_V_OPEN_LINK), kText, false, false, false);
            y += 6.f;
        }
        // under them: what an install changes, as the game's box lists it
        for (auto& ln : c.lines) {
            text(W8(suite_line_text(ln, language())), g_f.sub, x0 + 18.f, y, rw - 36.f, 24.f, kTextSoft);
            y += 24.f;
        }
        if (c.unversioned > 0 && (c.state == SuiteCheck::Current || c.state == SuiteCheck::Available)) {
            if (!c.lines.empty()) y += 6.f;
            const std::wstring old = T(T_UP_OLD);
            const float h = std::max(21.f, text_h(old, g_f.value_wrap, rw - 36.f));
            text(old, g_f.value_wrap, x0 + 18.f, y, rw - 36.f, h + 4.f, kTextSoft);
            y += h + 4.f;
        }
        rt->PopAxisAlignedClip();
        // what was measured: the page's height, each row's place (to bring the selected one into view), the game's thin blue bar
        a.opt_h = y + a.opt_scroll - top;
        a.opt_row_y.assign(opt_rows(), {0.f, 0.f});
        for (size_t i = hits0; i < a.hits.size(); ++i)
            if (a.hits[i].a == A_ROW && a.hits[i].item >= 0 && a.hits[i].item < (int)a.opt_row_y.size())
                a.opt_row_y[a.hits[i].item] = {a.hits[i].r.top - top + a.opt_scroll, a.hits[i].r.bottom - top + a.opt_scroll};
        if (a.opt_h > a.opt_view + 1.f) {
            const float bx = x0 + rw + 8.f;
            fill(D2D1::RectF(bx, top, bx + 3.f, bottom), 0xFFFFFF, 0.08f);
            const float th = std::max(30.f, a.opt_view * a.opt_view / a.opt_h);
            const float ty = top + (a.opt_view - th) * (a.opt_scroll / (a.opt_h - a.opt_view));
            fill(D2D1::RectF(bx, ty, bx + 3.f, ty + th), 0x1E6FD9);
        }
    }

    // A checkbox, its left edge at x, centred on cy, side s: an empty square (the row text's colour, dim when it cannot be ticked),
    // or filled with the accent blue and a white tick. On the selected row (light): a dark outline, a deeper blue
    void checkbox(float x, float cy, float s, bool checked, bool enabled, bool selected) {
        static ID2D1StrokeStyle* round = nullptr;   // round caps and joins: the tick's corner stays clean
        if (!round)
            g_d2d->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                                                                 D2D1_LINE_JOIN_ROUND), nullptr, 0, &round);
        const float l = std::floor(x), t = std::floor(cy - s / 2);
        const D2D1_RECT_F b = D2D1::RectF(l, t, l + s, t + s);
        if (checked && enabled) {
            rt->FillRoundedRectangle(D2D1::RoundedRect(b, 3.f, 3.f), B(selected ? kBlueDeep : 0x1E6FD9));
            ID2D1PathGeometry* g = nullptr;
            g_d2d->CreatePathGeometry(&g);
            ID2D1GeometrySink* k = nullptr;
            if (g && SUCCEEDED(g->Open(&k))) {
                k->BeginFigure(D2D1::Point2F(l + s * 0.24f, t + s * 0.53f), D2D1_FIGURE_BEGIN_HOLLOW);
                k->AddLine(D2D1::Point2F(l + s * 0.43f, t + s * 0.71f));
                k->AddLine(D2D1::Point2F(l + s * 0.77f, t + s * 0.31f));
                k->EndFigure(D2D1_FIGURE_END_OPEN);
                k->Close();
                k->Release();
                rt->DrawGeometry(g, B(0xFFFFFF), 2.2f, round);
            }
            release(g);
            return;
        }
        const uint32_t c = selected ? kDark : enabled ? kText : kTextDim;
        rt->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(b.left + 0.75f, b.top + 0.75f, b.right - 0.75f, b.bottom - 0.75f), 2.5f, 2.5f),
                                 B(c, enabled ? 0.95f : 0.7f), 1.5f);
    }

    // ---- More > Uninstall: the tick rows (a checkbox before each label), the action row, the focused row said in full under
    // them; once started, one panel at a time (uninstall_panel) ----
    void uninstall_page() {
        const float x0 = 36.f, rw = std::min(a.W - 72.f, 860.f), rh = 40.f, top = 112.f, bottom = a.H - 100.f;
        a.list_rect = D2D1::RectF(x0, top, x0 + rw, bottom);
        if (a.un_stage > 0) { uninstall_panel(); return; }
        float y = top;
        for (int row = 0; row < UN_ROWS; ++row) {
            if (row == UN_GO) y += 10.f;
            const bool on = un_row_on(a, row), sel = a.un_sel == row;
            const D2D1_RECT_F r = D2D1::RectF(x0, y, x0 + rw, y + rh);
            row_shell(r, sel, !sel && a.mouse.x >= 0 && hit_at(r));
            a.hits.push_back({r, A_ROW, row, false});
            const std::wstring label = row == UN_SUITE ? std::wstring(L"SF6 OVERDRIVE EDITION") : row == UN_MANAGER ? T(T_TITLE)
                                     : row == UN_MODS ? T(T_UN_ROW_MODS) : row == UN_ALL ? T(T_UN_ROW_ALL)
                                     : row == UN_STEAM ? T(T_UNINSTALL_STEAM_CHECK) : T(T_V_UNINSTALL);
            const uint32_t lc = sel ? kDark : on ? kText : kTextDim;
            if (row == UN_GO) {   // the action: its word, a chevron (dim while nothing is ticked)
                marquee(label, g_f.row, x0 + 18.f, y, rw - 80.f, rh, lc, sel, 0);
                chevron(r.right - 26.f, y + rh / 2, false, lc, 0.8f);
                y += rh + 6.f;
                continue;
            }
            const bool ticked = row == UN_STEAM ? a.un_verify && on : a.un_tick[row];
            const float box = 19.f, lx = x0 + 18.f + box + 12.f;
            checkbox(x0 + 18.f, y + rh / 2, box, ticked, on, sel);
            // a row that cannot be ticked says why at the right, dim (Steam's: its note says it)
            std::wstring v;
            if (!on && row == UN_SUITE) v = T(T_UP_NOT_INSTALLED);
            else if (!on && row == UN_MANAGER) v = T(T_UP_NOT_INSTALLED);
            else if (!on && (row == UN_MODS || row == UN_ALL)) v = T(T_UN_V_NONE);
            const float vtw = v.empty() ? 0.f : text_w(v, g_f.cat);
            if (!v.empty()) text(v, g_f.cat, r.right - 18.f - vtw, y, vtw + 4.f, rh, sel ? kDark : kTextDim);
            marquee(label, g_f.row, lx, y, r.right - lx - 18.f - (vtw > 0 ? vtw + 24.f : 0.f), rh, lc, sel, 0);
            y += rh + 6.f;
        }
        // the focused row, said in full
        std::wstring more;
        switch (a.un_sel) {
            case UN_SUITE:
                more = T(T_UN_NOTE_SUITE);
                if (a.un_scan.dinput8 || a.un_scan.ref_backup) more += L" " + T(T_UN_NOTE_SUITE_REF);
                break;
            case UN_MANAGER: more = T(T_UN_NOTE_MANAGER); break;
            case UN_MODS: {
                std::wstring names;
                for (auto& m : a.un_scan.mod_folders) names += (names.empty() ? L"" : L", ") + m.substr(m.find_last_of(L'\\') + 1);
                more = T(T_UN_NOTE_MODS);
                if (!names.empty()) more += L" " + T(T_UN_NOTE_MODS_HERE, {to_utf8(names)});
                break;
            }
            case UN_ALL:
                more = T(T_UN_NOTE_ALL);
                if (a.un_scan.dinput8 || a.un_scan.ref_backup) more += L" " + T(T_UN_NOTE_SUITE_REF);
                break;
            case UN_STEAM:
                more = T(T_UNINSTALL_STEAM_MORE);
                if (a.un_scan.others) more += L" " + T(T_UNINSTALL_STEAM_OTHERS);
                if (!a.un_tick[UN_SUITE]) more += L" " + T(T_UN_NOTE_STEAM_SUITE);
                break;
            default: more = T(un_row_on(a, UN_GO) ? T_UN_NOTE_GO : T_UN_NOTE_GO_NONE); break;
        }
        y += 14.f;
        line(x0 + 18.f, y, x0 + rw - 18.f, y, kLine, 0.35f);
        y += 14.f;
        const float mh = std::max(21.f, text_h(more, g_f.value_wrap, rw - 36.f));
        text(more, g_f.value_wrap, x0 + 18.f, y, rw - 36.f, std::min(mh + 4.f, bottom - y), kTextSoft);
    }

    // The run's panels: its progress, then what it did (a line each, the ones that went wrong in red), Steam's check asked, the
    // Manager's own removal; one button under them (F)
    void uninstall_panel() {
        const UninstallResult& r = a.un_result;
        const float cx = a.W / 2;
        float y = a.H >= 660.f ? 120.f : 96.f;
        struct Line { std::wstring s; uint32_t c; };
        std::vector<Line> lines;
        TextId title = T_UN_DONE_TITLE;
        if (a.un_stage == 1) title = T_UN_RUNNING_TITLE;
        else if (a.un_stage == 2 && !r.refused.empty()) title = T_UN_STOPPED_TITLE;
        else if (a.un_stage == 3) title = T_UN_STEAM_TITLE;
        else if (a.un_stage == 4) title = T_UN_MANAGER_TITLE;
        else if (!r.errors.empty() || r.ags == UninstallResult::AgsFailed) title = T_UN_PARTLY_TITLE;
        small_caps(T(title), g_f.drop_title, 30.f, 22.f, cx, y, 0xFFFFFF, 1.6f, true);
        y += 64.f;
        if (a.un_stage == 1) {   // the count and the bar
            const int total = std::max(1, a.un_total), done = std::min(a.un_done, total);
            centre_line(a.un_total > 0 ? T(T_UN_PROGRESS, {std::to_string(done), std::to_string(total)}) : T(T_UNINSTALL_RUNNING), y, 30.f, kText, false, true);
            y += 46.f;
            const float w = std::min(560.f, a.W - 160.f), x = std::floor(cx - w / 2);
            fill(D2D1::RectF(x, y, x + w, y + 4.f), 0xFFFFFF, 0.10f);
            fill(D2D1::RectF(x, y, x + w * (a.un_total > 0 ? float(done) / total : 0.f), y + 4.f), 0x1E6FD9);
            a.animating = true;
            return;
        }
        if (a.un_stage == 2 && !r.refused.empty()) {
            const Msg m = r.refused == "game running" ? Msg{T_UNINSTALL_CLOSE_GAME, {}} : r.refused == "paks being built" ? Msg{T_UNINSTALL_WAIT, {}}
                                                                                       : Msg{T_UNINSTALL_STOPPED, {cause(r.refused)}};
            lines.push_back({T(m), kRed});
        } else if (a.un_stage == 2) {
            const bool steam = a.un_tick[UN_SUITE] && a.un_verify;
            if (a.un_tick[UN_SUITE]) lines.push_back({T(T_UN_RES_DELETED, {std::to_string(r.removed.size())}), kText});
            if (r.ags == UninstallResult::AgsRestored) lines.push_back({T(T_UNINSTALL_AGS_BACK), kText});
            else if (r.ags == UninstallResult::AgsDeleted) lines.push_back({T(steam ? T_UNINSTALL_AGS_STEAM_CHECK : T_UNINSTALL_AGS_STEAM), kYellow});
            if (r.recycled_mods > 0) lines.push_back({T(T_UN_RES_MODS, {std::to_string(r.recycled_mods)}), kText});
            if (r.recycled_data > 0) lines.push_back({T(T_UN_RES_DATA), kText});
            else if (a.un_tick[UN_SUITE] && !a.un_tick[UN_MODS]) lines.push_back({T(T_UNINSTALL_DATA_KEPT), kTextSoft});
            else if (a.un_tick[UN_SUITE]) lines.push_back({T(T_UN_RES_DATA_KEPT), kTextSoft});
            if (!a.un_tick[UN_SUITE] && r.recycled_mods > 0 && a.un_scan.suite) lines.push_back({T(T_UN_RES_REBUILD), kTextSoft});
            if (r.ref == UninstallResult::RefKept) lines.push_back({T(T_UN_RES_REF_KEPT), kText});
            else if (r.ref == UninstallResult::RefRemoved) lines.push_back({T(T_UN_RES_REF_REMOVED), kText});
            else if (r.ref == UninstallResult::RefRestored) lines.push_back({T(T_UN_RES_REF_RESTORED), kText});
            if (!r.fluffy_mod.empty()) lines.push_back({T(T_UNINSTALL_FLUFFY, {to_utf8(r.fluffy_mod)}), kYellow});
            if (!r.errors.empty()) {
                std::string names;
                const std::vector<std::string>& v = r.in_use.empty() ? r.errors : r.in_use;
                for (size_t i = 0; i < v.size() && i < 4; ++i) names += (i ? ", " : "") + v[i].substr(0, v[i].find(':'));
                if (v.size() > 4) names += ", ...";
                lines.push_back({T(T_UN_RES_ERRORS, {names}), kRed});
            }
        } else if (a.un_stage == 3) {
            if (r.steam == UninstallResult::SteamOpened) lines.push_back({T(T_UN_STEAM_FOLLOW), kText});
            else lines.push_back({T(T_UNINSTALL_STEAM_FAILED), kRed});
        } else if (a.un_stage == 4) {
            lines.push_back({T(T_UN_MANAGER_STEP), kText});
            if (!a.un_mgr_fail.empty()) lines.push_back({T(T_REMOVE_FAILED, {cause(a.un_mgr_fail)}), kRed});
        }
        for (auto& l : lines) {
            const float h = centre_wrap(l.s, y, l.c);
            y += std::max(26.f, h) + 10.f;
        }
        y += 24.f;
        const float by = std::max(y + 30.f, std::min(a.H - 160.f, y + 60.f));
        big_button(by, T(uninstall_button(a)), A_UN_NEXT, true);
    }

    // ---- the Crash report page: the crash found and its two rows at the left, what the report holds at the right ----
    void crash_page() {
        const float x0 = 36.f, x1 = 36.f + std::floor((a.W - 72.f) * 0.5f), top = 108.f, bottom = a.H - 100.f;
        const float rw = x1 - x0, rh = 40.f, vw = std::min(260.f, rw * 0.42f);
        a.list_rect = D2D1::RectF(x0, top, x1, bottom);
        const CrashLook& k = a.crash;
        float y = top;
        panel_band(x0, x1, y, T(T_CR_FOUND));
        y += 40.f;
        auto para = [&](const std::wstring& s, uint32_t col, IDWriteTextFormat* f, float x, float w) {
            const float h = std::max(21.f, text_h(s, f, w));
            text(s, f, x, y, w, h + 4.f, col);
            y += h + 6.f;
        };
        // the crash: when, from the dump, else the log alone, else none
        {
            std::wstring v;
            uint32_t c = kText;
            if (a.game_dir.empty()) { v = T(R_NO_GAME); c = kYellow; }
            else if (k.has_dump) {
                const double h = k.dump_age_h;
                v = T(T_CR_STATE_DUMP, {h < 1 ? tr(T_CR_MINUTES, {std::to_string((int)std::lround(h * 60))})
                                        : h < 48 ? tr(T_CR_HOURS, {std::to_string((int)std::lround(h))})
                                        : tr(T_CR_DAYS, {std::to_string((int)std::lround(h / 24))})});
                v += L"  \u00B7  " + W8(k.dump_time);
            } else if (k.has_log) v = T(T_CR_STATE_LOG);
            else { v = T(T_CR_NONE); c = kTextDim; }
            para(v, c, g_f.row, x0 + 18.f, rw - 36.f);
            if (k.steam_exit) para(T(T_CR_STEAM_EXIT), kYellow, g_f.value_wrap, x0 + 18.f, rw - 36.f);
            else if (k.has_dump && k.dump_age_h > 24) para(T(T_CR_OLD_DUMP), kYellow, g_f.value_wrap, x0 + 18.f, rw - 36.f);
            if (!k.steam_exit && k.has_log && !k.log_has_crash) para(T(T_CR_NO_CRASH_LOG), kYellow, g_f.value_wrap, x0 + 18.f, rw - 36.f);
        }
        y += 10.f;
        {   // the dump in the report: Yes / No
            const bool sel = a.crash_sel == CR_DUMP, can = k.has_dump && !a.crash_busy;
            const D2D1_RECT_F r = D2D1::RectF(x0, y, x1, y + rh);
            row_shell(r, sel, !sel && a.mouse.x >= 0 && hit_at(r));
            a.hits.push_back({r, A_ROW, CR_DUMP, false});
            marquee(T(T_O_CRASH_DUMP), g_f.row, x0 + 18.f, y, rw - vw - 36.f, rh, sel ? kDark : kText, sel, 0);
            value_control(D2D1::RectF(r.right - 6.f - vw, y, r.right - 6.f, y + rh),
                          k.has_dump ? T(a.crash_dump ? T_YES : T_NO) : std::wstring(L"\u2014"), sel, can, CR_DUMP, false,
                          sel ? kDark : a.crash_dump && k.has_dump ? kYellow : kText);
            y += rh + 6.f;
        }
        {   // the action, a row of its own (F does it from anywhere on the page)
            const bool sel = a.crash_sel == CR_MAKE, can = !a.crash_busy && !a.game_dir.empty() && (k.has_log || k.has_dump);
            const D2D1_RECT_F r = D2D1::RectF(x0, y, x1, y + rh);
            row_shell(r, sel, !sel && can && a.mouse.x >= 0 && hit_at(r));
            if (can || sel) a.hits.push_back({r, A_ROW, CR_MAKE, false});
            const std::wstring s = a.crash_busy ? T(T_CR_MAKING) : T(T_H_MAKE_REPORT);
            marquee(s, g_f.row, x0 + 18.f, y, rw - 36.f, rh, sel ? kDark : can ? kText : kTextDim, sel, 0);
            if (a.crash_busy) { spinner(x0 + 30.f + text_w(s, g_f.row), y + rh / 2, sel ? kBlueDeep : kBlue); a.animating = true; }
            y += rh + 6.f;
        }
        {   // the send: only once a report is made, and only when pressed
            const bool sel = a.crash_sel == CR_SEND, can = a.crash_last.ok && !a.crash_last.steam_exit && !a.send_busy && !a.crash_busy;
            const D2D1_RECT_F r = D2D1::RectF(x0, y, x1, y + rh);
            row_shell(r, sel, !sel && can && a.mouse.x >= 0 && hit_at(r));
            if (can || sel) a.hits.push_back({r, A_ROW, CR_SEND, false});
            const std::wstring s = a.send_busy ? T(T_CR_SENDING) : T(T_H_SEND);
            marquee(s, g_f.row, x0 + 18.f, y, rw - 36.f, rh, sel ? kDark : can ? kText : kTextDim, sel, 0);
            if (a.send_busy) { spinner(x0 + 30.f + text_w(s, g_f.row), y + rh / 2, sel ? kBlueDeep : kBlue); a.animating = true; }
            y += rh + 18.f;
        }
        // made: where it is, and what to do with it
        if (a.crash_last.ok) {
            text(T(T_CR_ZIP), g_f.label, x0 + 4.f, y, rw, 24.f, kBlue);
            y += 26.f;
            para(W8(to_utf8(a.crash_last.zip)) + L"  (" + std::to_wstring((a.crash_last.zip_size + 1023) / 1024) + L" KB)", 0xE6E6E6,
                 g_f.value_wrap, x0 + 14.f, rw - 18.f);
            // the send's outcome: sent, sent in place of an earlier send of this crash, or why not (the zip stays)
            if (a.sent_tried && !a.send_busy) {
                const CrashSent& sr = a.send_last;
                const std::string kb = std::to_string((sr.bytes + 1023) / 1024);
                para(sr.ok ? T(sr.replaced ? T_CR_SENT_REPLACED : T_CR_SENT, {kb}) : T(T_CR_NOT_SENT, {tr(sr.why)}),
                     sr.ok ? kYellow : kRed, g_f.value_wrap, x0 + 14.f, rw - 18.f);
                if (sr.ok && sr.dump_left_out) para(T(T_CR_SENT_NO_DUMP), kYellow, g_f.value_wrap, x0 + 14.f, rw - 18.f);
            } else if (!a.crash_last.steam_exit) {
                para(T(T_CR_THEN_TEXT), kTextSoft, g_f.value_wrap, x0 + 14.f, rw - 18.f);
            }
        } else if (!k.steam_exit) {
            text(T(T_CR_THEN), g_f.label, x0 + 4.f, y, rw, 24.f, kBlue);
            y += 26.f;
            para(T(T_CR_THEN_TEXT), kTextSoft, g_f.value_wrap, x0 + 14.f, rw - 18.f);
        }
        vrule(x1 + 22.f, 112.f, a.H - 104.f, 0.55f);

        // at the right: what the report holds, in plain words
        const float px = x1 + 48.f, pr = a.W - 36.f, lx = px + 22.f, vx = px + 32.f, pw = pr - vx - 4.f;
        panel_band(px, pr, top, T(T_CR_HOLDS));
        const float y0 = top + 40.f;
        a.panel_rect = D2D1::RectF(px, top, pr, bottom);
        a.panel_view = bottom - y0;
        a.panel_scroll = std::max(0.f, std::min(a.panel_scroll, std::max(0.f, a.panel_h - a.panel_view)));
        Fade pf = push_fade(D2D1::RectF(px, y0 - 2.f, pr + 2.f, bottom), 0.f, 0.f, a.panel_h > a.panel_view + 1.f ? 28.f : 0.f);
        y = y0 - a.panel_scroll;
        auto item = [&](const wchar_t* file, TextId what, bool on) {
            text(file, g_f.label, lx, y, pr - lx, 24.f, on ? kBlue : kTextDim);
            y += 24.f;
            para(T(what), on ? 0xE6E6E6 : kTextDim, g_f.value_wrap, vx, pw);
            y += 4.f;
        };
        item(L"report.txt", T_CR_F_REPORT, true);
        item(L"re2_framework_log.txt", T_CR_F_LOG, k.has_log || a.game_dir.empty());
        item(L"sf6core.log", T_CR_F_CORE, true);
        item(L"SF6_StageSlots.log", T_CR_F_STAGES, true);
        item(L"native_log.txt", T_CR_F_COSTUMES, true);
        item(L"reframework_crash.dmp", T_CR_F_DUMP, k.has_dump && a.crash_dump);
        y += 6.f;
        text(T(T_CR_TAKEN), g_f.label, lx, y, pr - lx, 24.f, kBlue);
        y += 24.f;
        para(T(T_CR_TAKEN_TEXT), 0xE6E6E6, g_f.value_wrap, vx, pw);
        y += 4.f;   // the send: what goes, where, under which account; or why it cannot go
        text(T(T_CR_SEND_HEAD), g_f.label, lx, y, pr - lx, 24.f, kBlue);
        y += 24.f;
        para(T(a.crash_signed ? T_CR_SEND_WHAT : T_CR_NO_SIGNIN), a.crash_signed ? 0xE6E6E6 : kYellow, g_f.value_wrap, vx, pw);
        pop_fade(pf);
        const float h_before = a.panel_h;
        a.panel_h = y + a.panel_scroll - y0;
        if (std::fabs(a.panel_h - h_before) > 1.f) a.animating = true;   // laid out with the height of before: once more
        if (a.panel_h > a.panel_view + 1.f) {   // the game's thin scroll bar
            const float bx = pr - 3.f;
            fill(D2D1::RectF(bx, y0, bx + 3.f, bottom), 0xFFFFFF, 0.08f);
            const float th = std::max(30.f, a.panel_view * a.panel_view / a.panel_h);
            const float ty = y0 + (a.panel_view - th) * (a.panel_scroll / (a.panel_h - a.panel_view));
            fill(D2D1::RectF(bx, ty, bx + 3.f, ty + th), 0x1E6FD9);
        }
    }

    // ---- the red lines of the mods whose files are gone (Home and Installed): the line, Reinstall, Remove ----
    // A small button in the Undo bar's look; the one the keys are on has a white frame; Remove turns red under the pointer
    D2D1_RECT_F lost_button(float x, float y, float w, float h, const std::wstring& lab, Action act, int idx, bool focus, bool danger) {
        const D2D1_RECT_F r = D2D1::RectF(x, y, x + w, y + h);
        const bool hot = a.mouse.x >= 0 && hit_at(r);
        const uint32_t bg = danger ? (hot || focus ? 0xD9382E : 0x2B2F3E) : (hot || focus ? 0x2A6FE0 : 0x1565D8);
        rt->FillRoundedRectangle(D2D1::RoundedRect(r, 7.f, 7.f), B(bg, 1.f));
        if (focus) rt->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(r.left - 2.f, r.top - 2.f, r.right + 2.f, r.bottom + 2.f), 9.f, 9.f), B(0xFFFFFF, 0.95f), 1.6f);
        const float lw = std::min(text_w(lab, g_f.footer), w - 12.f);
        text(lab, g_f.footer, std::floor(r.left + (w - lw) / 2), r.top, lw + 6.f, h, 0xFFFFFF);
        a.hits.push_back({r, act, idx});
        return r;
    }
    float lost_button_w(TextId id) { return std::min(190.f, text_w(T(id), g_f.footer) + 30.f); }

    // Installed: under the panel's title band, one row per mod (inst_panel made room for them)
    void lost_rows_installed(const InstPanel& ip) {
        const std::vector<int> v = lost_idx(a);
        if (a.lost_focus >= 2 * (int)v.size()) a.lost_focus = -1;
        float y = ip.top + 42.f;
        const bool rtl = language_rtl();
        for (int k = 0; k < (int)v.size(); ++k) {
            const NeedsReinstall& n = a.reinstall[v[k]];
            const D2D1_RECT_F row = D2D1::RectF(ip.px, y, ip.pr - 6.f, y + kLostRowH - 6.f);
            fill(row, 0xD9382E, 0.14f);
            fill(rtl ? D2D1::RectF(row.right - 4.f, row.top, row.right, row.bottom) : D2D1::RectF(row.left, row.top, row.left + 4.f, row.bottom), kRed);
            const float bh = 30.f, by = row.top + (row.bottom - row.top - bh) / 2;
            const float w1 = lost_button_w(T_LOST_REINSTALL), w2 = lost_button_w(T_LOST_REMOVE), gap = 8.f;
            const float bx2 = rtl ? row.left + 10.f : row.right - 10.f - w2, bx1 = rtl ? bx2 + w2 + gap : bx2 - gap - w1;
            lost_button(bx1, by, w1, bh, T(T_LOST_REINSTALL), A_LOST_REINSTALL, v[k], a.lost_focus == 2 * k, false);
            lost_button(bx2, by, w2, bh, T(T_LOST_REMOVE), A_LOST_REMOVE, v[k], a.lost_focus == 2 * k + 1, true);
            const float tl = rtl ? bx1 + w1 + 14.f : row.left + 16.f, tr = rtl ? row.right - 16.f : bx1 - 14.f;
            marquee(T(T_LOST_LINE, {keep_pak_lost_name(n)}), g_f.footer, tl, row.top, tr - tl, row.bottom - row.top, kRed, true, 0);
            y += kLostRowH;
        }
    }

    // Home: under the suite's button, a centred red line per mod and its two buttons; then what the last Reinstall / Remove did
    float home_lost(float y0) {
        float y = y0;
        const std::vector<int> v = lost_idx(a);
        if (a.lost_focus >= 2 * (int)v.size()) a.lost_focus = -1;
        for (int k = 0; k < (int)v.size(); ++k) {
            const NeedsReinstall& n = a.reinstall[v[k]];
            y += 16.f;
            y += centre_wrap(T(T_LOST_LINE, {keep_pak_lost_name(n)}), y, kRed) + 10.f;
            const float w1 = lost_button_w(T_LOST_REINSTALL), w2 = lost_button_w(T_LOST_REMOVE), gap = 12.f, bh = 34.f;
            const float x1 = std::floor(a.W / 2 - (w1 + w2 + gap) / 2);
            const bool rtl = language_rtl();
            lost_button(rtl ? x1 + w2 + gap : x1, y, w1, bh, T(T_LOST_REINSTALL), A_LOST_REINSTALL, v[k], a.lost_focus == 2 * k, false);
            lost_button(rtl ? x1 : x1 + w1 + gap, y, w2, bh, T(T_LOST_REMOVE), A_LOST_REMOVE, v[k], a.lost_focus == 2 * k + 1, true);
            y += bh + 6.f;
        }
        if (a.lost_note.id != T__COUNT) { y += 12.f; y += centre_wrap(T(a.lost_note), y, a.lost_note_error ? kRed : kYellow) + 6.f; }
        return y - y0;
    }

    // ---- the Installed page: the mod folders at the left, what the selected one holds at the right ----
    void installed() {
        const float x0 = 36.f, x1 = 36.f + std::floor((a.W - 72.f) * 0.33f);
        const float top = 126.f, bottom = a.H - 100.f;
        a.list_rect = D2D1::RectF(x0, top, x1, bottom);
        text(upper(T(T_COL_CATEGORY)), g_f.caption, x0 + 18.f, 102.f, x1 - x0 - 18.f, 20.f, 0x8E94A6);
        const float rh = 40.f, gap = 8.f, rw = x1 - x0 - 14.f;
        float y = top;
        for (int i = 0; i < (int)a.inst.size(); ++i) {
            const InstCat& c = a.inst[i];
            const bool held = i == a.cat && a.inst_grid;   // the cursor is in its grid: the row keeps the blue bar only
            const bool sel = i == a.cat && !held;
            const D2D1_RECT_F r = D2D1::RectF(x0, y, x0 + rw, y + rh);
            row_shell(r, sel, !sel && a.mouse.x >= 0 && hit_at(r));
            if (held) fill(D2D1::RectF(r.left, r.top + 9.f, r.left + 5.f, r.bottom), kBar);
            a.hits.push_back({r, A_CAT, i});
            const std::wstring n = std::to_wstring(c.count);
            const float nw = text_w(n, g_f.cat);
            marquee(T(c.label), g_f.row, x0 + 18.f, y, rw - 18.f - nw - 34.f, rh, sel ? kDark : c.count ? kText : 0x9A9DA6, sel, 0);
            text(n, g_f.cat, r.right - 18.f - nw, y, nw + 4.f, rh, sel ? kBlueDeep : c.count ? kBlue : kTextDim);
            y += rh + gap;
        }
        vrule(x1 + 22.f, 112.f, a.H - 104.f, 0.55f);

        const InstPanel ip = inst_panel(a);
        const float px = ip.px, pr = ip.pr, ptop = ip.top;
        a.panel_rect = D2D1::RectF(px, ptop, pr, bottom);
        const InstCat* c = a.cat >= 0 && a.cat < (int)a.inst.size() ? &a.inst[a.cat] : nullptr;
        const bool only = c && hidden_filter(a, *c);   // V: the mods with a hidden outfit only
        panel_band(px, pr, ptop, !c ? std::wstring() : only ? T(T_I_HIDDEN_TITLE, {tr(c->label)}) : T(c->label));
        lost_rows_installed(ip);
        const float y0 = ip.y0;
        if (c && c->fluffy) {   // "Replace only", On / Off: over all of Fluffy's mods, so above them (R, or a click)
            const D2D1_RECT_F r = D2D1::RectF(ip.lx, y0 - kFluffyRowH + 4.f, ip.gx1, y0 - 12.f);
            const bool hot = a.mouse.x >= 0 && hit_at(r);
            row_shell(r, false, hot);
            const std::wstring v = T(a.fluffy_only ? T_V_ON : T_V_OFF);
            const float vw = text_w(v, g_f.cat);
            marquee(T(T_FLUFFY_ONLY), g_f.row, r.left + 18.f, r.top, r.right - r.left - vw - 60.f, r.bottom - r.top, kText, hot, 0);
            text(v, g_f.cat, r.right - 18.f - vw, r.top, vw + 4.f, r.bottom - r.top, a.fluffy_only ? kBlue : 0x9A9DA6);
            a.hits.push_back({r, A_FLUFFY_ONLY});
        }
        // the grid of pictures: its height is known before anything is drawn
        const bool pictures = c && c->pictures && !c->groups.empty();
        const bool colours = c && c->colours && !c->groups.empty();   // the colour mods: a row each
        const Grid grid = pictures || colours ? grid_layout(a) : Grid();
        if (pictures || colours) a.panel_h = grid.height;
        const bool music = c && c->music && !a.game_dir.empty();
        if (music) a.panel_h = music_height(a);
        const float h_before = a.panel_h;
        a.panel_view = bottom - y0;
        a.panel_scroll = std::max(0.f, std::min(a.panel_scroll, std::max(0.f, a.panel_h - a.panel_view)));
        Fade pf = push_fade(D2D1::RectF(px, y0 - 2.f, pr + 2.f, bottom), 0.f, 0.f, a.panel_h > a.panel_view + 1.f ? 28.f : 0.f);
        float py = y0 - a.panel_scroll;
        const float lx = px + 22.f;
        auto group_name = [&](const InstGroup& g) {
            return g.kind == InstGroup::Character ? g.name : T(g.kind == InstGroup::Several ? T_I_SEVERAL : g.kind == InstGroup::Common ? T_VFX_COMMON : T_I_ALL_CHARS);
        };
        if (music) {
            music_panel(ip, py, y0, bottom);
            py += music_height(a);
        } else if (!c || c->groups.empty()) {
            // nothing here: said plainly, with the way to add some
            const float mx = (px + pr) / 2, my = y0 + std::max(60.f, (bottom - y0) * 0.36f);
            text(T(T_I_EMPTY), g_f.line, px, my - 36.f, pr - px, 34.f, kTextDim);
            if (!c || !c->fluffy) home_link(my + 14.f, T_TAB_SORT, A_ADD_LINK, mx);
        } else if (only && grid.cells.empty()) {
            // V and no outfit of the category hidden: said plainly
            const float my = y0 + std::max(60.f, (bottom - y0) * 0.36f);
            const std::wstring s = T(T_I_NONE_HIDDEN);
            if (text_w(s, g_f.line) > pr - px - 40.f) marquee(s, g_f.line, px + 20.f, my - 36.f, pr - px - 40.f, 34.f, kTextDim, true, 0);
            else text(s, g_f.line, px, my - 36.f, pr - px, 34.f, kTextDim);
        } else if (pictures || colours) {
            // a section per character: its name, how many mods it has, then their pictures (the colour mods: a row each)
            for (auto& hd : grid.heads) {
                const float y = py + hd.y;
                if (y + kHeadH < y0 - 4.f || y > bottom) continue;
                const InstGroup& g = c->groups[hd.group];
                const std::wstring n = std::to_wstring(hd.count);
                const float nw = text_w(n, g_f.cat);
                marquee(group_name(g), g_f.label, lx, y, ip.gx1 - lx - nw - 16.f, 24.f, kBlue, false, 0);
                text(n, g_f.cat, ip.gx1 - nw, y, nw + 4.f, 24.f, 0x8E94A6);
                line(lx, y + 26.5f, ip.gx1, y + 26.5f, kLine, 0.22f);
            }
            const int side = picture_side(256);
            for (int i = 0; i < (int)grid.cells.size(); ++i) {
                const GridCell& gc = grid.cells[i];
                const D2D1_RECT_F r = D2D1::RectF(gc.r.left, py + gc.r.top, gc.r.right, py + gc.r.bottom);
                if (r.bottom < y0 - 4.f || r.top > bottom) continue;   // only what shows asks for its picture
                const InstGroup& g = c->groups[gc.group];
                const InstEntry& e = g.entries[gc.entry];
                const std::wstring epath = entry_path(a, *c, g, e);
                const bool cursor = a.inst_grid && i == a.inst_sel;
                const bool sel = cursor || in_multi(a, epath);
                const D2D1_RECT_F vis = D2D1::RectF(r.left, std::max(r.top, y0), r.right, std::min(r.bottom, bottom));
                const bool over = a.mouse.x >= 0 && hit_at(vis);
                if (colours) {
                    // a colour mod: a row, its name (scrolled when the cursor is on it), what it is at the right, the remove control at its end
                    row_shell(r, sel, !sel && over, 7.f, true);
                    const bool folder = dir_exists_w(epath);
                    const size_t dot = e.name.find_last_of(L'.');
                    const bool user2 = lower_w(e.name).size() > 7 && lower_w(e.name).compare(lower_w(e.name).size() - 7, 7, L".user.2") == 0;
                    const std::wstring tag = folder || dot == std::wstring::npos ? std::wstring() : user2 ? L"USER.2" : upper(e.name.substr(dot + 1));
                    const float tw = tag.empty() ? 0.f : text_w(tag, g_f.cat) + 12.f, rr = r.right - 40.f;
                    marquee(mod_clean_name(e.name), g_f.sub, r.left + 16.f, r.top, rr - tw - r.left - 22.f, r.bottom - r.top, sel ? kDark : kText, sel, 0);
                    if (!tag.empty()) text(tag, g_f.cat, rr - tw + 6.f, r.top, tw, r.bottom - r.top, sel ? 0x4A4E58 : 0x7D8292);
                    a.hits.push_back({vis, A_CELL, i});
                    if ((over || cursor) && !a.game_dir.empty() && r.top >= y0 - 1.f && r.bottom <= bottom + 1.f) remove_button(r.right - 22.f, (r.top + r.bottom) / 2, i);
                    continue;
                }
                const bool strip = show_strips(a, *c);   // the costumes: their outfits' rows under the card
                const D2D1_RECT_F card = strip ? D2D1::RectF(r.left, r.top, r.right, r.top + grid.pic_h + kNameH) : r;
                cell(card, grid.pic_h, mod_clean_name(e.name), picture(epath, e.stamp, side), sel, !sel && over);
                if (strip) hidden_band(card, grid.pic_h, e, sel, cursor || over);
                if (needs_reinstall(a, *c, g, e)) {   // a band over the picture's foot, the words in full (wrapped)
                    const std::wstring ns = T(T_I_REINSTALL);
                    const float bw = r.right - r.left - 14.f;
                    if (IDWriteTextLayout* l = layout(ns, g_f.sub_wrap, bw - 12.f, 1000.f)) {
                        DWRITE_TEXT_METRICS tm{};
                        l->GetMetrics(&tm);
                        const D2D1_RECT_F br = D2D1::RectF(r.left + 7.f, r.top + grid.pic_h - tm.height - 14.f, r.right - 7.f, r.top + grid.pic_h - 3.f);
                        fill(br, 0x000000, 0.80f);
                        rt->DrawTextLayout(D2D1::Point2F(br.left + 6.f, br.top + 5.f), l, B(kYellow), D2D1_DRAW_TEXT_OPTIONS_CLIP);
                        l->Release();
                    }
                }
                a.hits.push_back({vis, A_CELL, i});
                if (strip) {   // the last card of its line may widen its rows up to the grid's edge
                    const bool last = i + 1 >= (int)grid.cells.size() || grid.cells[i + 1].r.top != gc.r.top;
                    outfit_rows(r, grid, i, g, e, cursor, over, last ? ip.gx1 : r.right, y0, bottom);
                }
                // the remove control: a small round button at the card's top right, there while the pointer is on the card or the
                // keyboard's cursor is (a click removes at once: the bar below offers the Undo)
                if ((over || cursor) && !c->fluffy && !a.game_dir.empty() && r.top >= y0 - 1.f && r.top + 44.f < bottom) remove_button(r.right - 22.f, r.top + 22.f, i);
            }
            py += grid.height;
        }
        pop_fade(pf);
        a.panel_h = py + a.panel_scroll - y0;
        if (std::fabs(a.panel_h - h_before) > 1.f) a.animating = true;   // laid out with the height of before: once more
        if (a.panel_h > a.panel_view + 1.f) {
            const float bx = pr - 3.f;
            fill(D2D1::RectF(bx, y0, bx + 3.f, bottom), 0xFFFFFF, 0.08f);
            const float th = std::max(30.f, a.panel_view * a.panel_view / a.panel_h);
            const float ty = y0 + (a.panel_view - th) * (a.panel_scroll / (a.panel_h - a.panel_view));
            fill(D2D1::RectF(bx, ty, bx + 3.f, ty + th), 0x1E6FD9);
        }
        undo_bar(bottom);
    }

    // The bar over the bottom of the panel after a removal: what was removed, and Undo (Ctrl+Z); it goes after 8 seconds
    void undo_bar(float bottom) {
        if (a.undo_items.empty()) return;
        const std::wstring msg = a.undo_names.size() == 1 ? T(T_I_REMOVED, {to_utf8(a.undo_names[0])})
                                                          : T(T_I_REMOVED_N, {std::to_string(a.undo_names.size())});
        const std::wstring lab = T(T_I_UNDO);
        const bool rtl = language_rtl();
        const float lw = text_w(lab, g_f.footer), bw = lw + 30.f;
        const float w = std::min(a.panel_rect.right - a.panel_rect.left - 24.f, std::max(340.f, text_w(msg, g_f.footer) + bw + 64.f)), h = 46.f;
        const float x0 = std::floor((a.panel_rect.left + a.panel_rect.right - w) / 2), y0 = bottom - h - 8.f;   // centred on the panel
        const D2D1_RECT_F r = D2D1::RectF(x0, y0, x0 + w, y0 + h);
        rt->FillRoundedRectangle(D2D1::RoundedRect(r, 11.f, 11.f), B(0x1A2036, 0.98f));
        rt->DrawRoundedRectangle(D2D1::RoundedRect(r, 11.f, 11.f), B(0xFFFFFF, 0.22f), 1.f);
        const D2D1_RECT_F br = rtl ? D2D1::RectF(r.left + 8.f, y0 + 7.f, r.left + 8.f + bw, y0 + h - 7.f)
                                   : D2D1::RectF(r.right - 8.f - bw, y0 + 7.f, r.right - 8.f, y0 + h - 7.f);
        const bool hot = a.mouse.x >= 0 && hit_at(br);
        rt->FillRoundedRectangle(D2D1::RoundedRect(br, 7.f, 7.f), B(hot ? 0x2A6FE0 : 0x1565D8, 1.f));
        text(lab, g_f.footer, br.left + 15.f, br.top, lw + 6.f, br.bottom - br.top, 0xFFFFFF);
        const float tx = rtl ? br.right + 14.f : r.left + 20.f, tw = rtl ? r.right - 20.f - tx : br.left - 14.f - tx;
        marquee(msg, g_f.footer, tx, y0, tw, h, kText, true, 0);
        a.hits.push_back({br, A_UNDO});
    }

    // ---- the crop tool: the picture with the square kept at the left, the disc as the Music Player shows it at the right ----
    void crop_page() {
        App::Crop& c = a.crop;
        const float x0 = 36.f, x1 = 36.f + std::floor((a.W - 72.f) * 0.56f), top = 108.f, bottom = a.H - 100.f;
        panel_band(x0, x1, top, T(T_CROP_ZONE, {to_utf8(c.series)}));
        // the picture, whole, in its box
        const D2D1_RECT_F area = D2D1::RectF(x0 + 4.f, top + 40.f, x1 - 4.f, bottom - 58.f);
        fill(area, 0x0A0E1D, 0.55f);
        rt->DrawRectangle(D2D1::RectF(area.left + 0.5f, area.top + 0.5f, area.right - 0.5f, area.bottom - 0.5f), B(kLine, 0.35f), 1.f);
        for (float cx : {area.left, area.right}) for (float cy : {area.top, area.bottom}) fill(D2D1::RectF(cx - 2.f, cy - 2.f, cx + 2.f, cy + 2.f), 0xD8D8D8, 0.9f);
        if (c.img.w > 0 && (!c.bmp || c.owner != rt)) {
            release(c.bmp);
            rt->CreateBitmap(D2D1::SizeU((UINT32)c.img.w, (UINT32)c.img.h), c.img.pbgra.data(), (UINT32)c.img.w * 4,
                             D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), &c.bmp);
            c.owner = rt;
        }
        const float bw = area.right - area.left - 24.f, bh = area.bottom - area.top - 24.f;
        c.k = std::min(bw / std::max(1, c.img.full_w), bh / std::max(1, c.img.full_h));
        const float dw = c.img.full_w * c.k, dh = c.img.full_h * c.k;
        const float ix = std::floor(area.left + (area.right - area.left - dw) / 2), iy = std::floor(area.top + (area.bottom - area.top - dh) / 2);
        c.box = D2D1::RectF(ix, iy, ix + dw, iy + dh);
        if (c.bmp) rt->DrawBitmap(c.bmp, c.box, 1.f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        // what is cut off, darkened; the square kept, its circle (the disc), its corners
        const float sx0 = ix + float((c.cx - c.side / 2) * c.k), sy0 = iy + float((c.cy - c.side / 2) * c.k), ss = float(c.side * c.k);
        const D2D1_RECT_F sq = D2D1::RectF(sx0, sy0, sx0 + ss, sy0 + ss);
        fill(D2D1::RectF(c.box.left, c.box.top, c.box.right, sq.top), 0x000000, 0.62f);
        fill(D2D1::RectF(c.box.left, sq.bottom, c.box.right, c.box.bottom), 0x000000, 0.62f);
        fill(D2D1::RectF(c.box.left, sq.top, sq.left, sq.bottom), 0x000000, 0.62f);
        fill(D2D1::RectF(sq.right, sq.top, c.box.right, sq.bottom), 0x000000, 0.62f);
        {   // the corners of the square, outside the disc: what the game cuts off, lightly darkened too
            ID2D1RectangleGeometry* rg = nullptr;
            ID2D1EllipseGeometry* eg = nullptr;
            ID2D1PathGeometry* pg = nullptr;
            g_d2d->CreateRectangleGeometry(sq, &rg);
            g_d2d->CreateEllipseGeometry(D2D1::Ellipse(D2D1::Point2F(sx0 + ss / 2, sy0 + ss / 2), ss / 2, ss / 2), &eg);
            g_d2d->CreatePathGeometry(&pg);
            ID2D1GeometrySink* sk = nullptr;
            if (rg && eg && pg && SUCCEEDED(pg->Open(&sk))) {
                rg->CombineWithGeometry(eg, D2D1_COMBINE_MODE_EXCLUDE, nullptr, sk);
                sk->Close();
                sk->Release();
                rt->FillGeometry(pg, B(0x000000, 0.38f));
            }
            release(pg); release(eg); release(rg);
        }
        rt->DrawRectangle(D2D1::RectF(sq.left + 0.5f, sq.top + 0.5f, sq.right - 0.5f, sq.bottom - 0.5f), B(0xFFFFFF, 0.55f), 1.f);
        rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(sx0 + ss / 2, sy0 + ss / 2), ss / 2, ss / 2), B(0xFFFFFF), 2.f);
        for (float cx : {sq.left, sq.right}) for (float cy : {sq.top, sq.bottom}) fill(D2D1::RectF(cx - 3.f, cy - 3.f, cx + 3.f, cy + 3.f), 0xFFFFFF);
        if (hit_at(c.box) || c.drag) a.animating = true;
        // under it: the picture's name and what is kept of it
        const std::wstring name = c.src.substr(c.src.find_last_of(L"\\/") + 1);
        marquee(T(T_CROP_SOURCE, {to_utf8(name)}), g_f.sub, x0 + 18.f, bottom - 54.f, x1 - x0 - 36.f, 24.f, kTextSoft, true, 0);
        const int side = (int)std::lround(c.side);
        marquee(T(T_CROP_INFO, {std::to_string(side), std::to_string(c.img.full_w), std::to_string(c.img.full_h)}), g_f.sub, x0 + 18.f,
                bottom - 30.f, x1 - x0 - 36.f, 24.f, 0x9A9EAA, true, 0);
        vrule(x1 + 22.f, 112.f, a.H - 104.f, 0.55f);

        // the preview: the disc, large and small, as the loader makes them (512 and 256) and the game draws them
        const float px = x1 + 48.f, pr = a.W - 36.f;
        panel_band(px, pr, top, T(T_CROP_PREVIEW));
        const float pw = pr - px;
        const float D = std::floor(std::min({(pw - 60.f) / 1.5f - 28.f, (bottom - top) * 0.46f, 300.f}));
        const D2D1_RECT_F plate = D2D1::RectF(px, top + 40.f, pr, top + 40.f + D + 44.f);
        {   // the Music Player's own dark, lit from the top right
            ID2D1LinearGradientBrush* g = nullptr;
            ID2D1GradientStopCollection* st = nullptr;
            D2D1_GRADIENT_STOP s[2] = { {0.f, rgb(0x1A2146)}, {1.f, rgb(0x0A0D1C)} };
            rt->CreateGradientStopCollection(s, 2, &st);
            rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(plate.right, plate.top), D2D1::Point2F(plate.left, plate.bottom)), st, &g);
            rt->FillRectangle(plate, g);
            release(g);
            release(st);
            rt->DrawRectangle(D2D1::RectF(plate.left + 0.5f, plate.top + 0.5f, plate.right - 0.5f, plate.bottom - 0.5f), B(kLine, 0.35f), 1.f);
        }
        const float s0 = c.img.full_w ? float(c.img.w) / c.img.full_w : 1.f;   // the bitmap's pixels per picture pixel
        const D2D1_RECT_F zone = D2D1::RectF(float((c.cx - c.side / 2) * s0), float((c.cy - c.side / 2) * s0),
                                             float((c.cx + c.side / 2) * s0), float((c.cy + c.side / 2) * s0));
        // the large one (512) and the small one (256) side by side, centred in the plate
        const float sm = std::floor(D / 2);
        const bool both = D + 40.f + sm < pw - 40.f;
        const float left = plate.left + std::floor((pw - (both ? D + 40.f + sm : D)) / 2);
        const float big_cx = left + D / 2, cy = plate.top + 22.f + D / 2;
        disc(big_cx, cy, D / 2, c.bmp, false, 4.f, &zone);
        if (both) disc(left + D + 40.f + sm / 2, cy + D / 2 - sm / 2, sm / 2, c.bmp, false, 3.f, &zone);
        // the advice, and what is saved
        float y = plate.bottom + 16.f;
        auto para = [&](const std::wstring& s, uint32_t col, IDWriteTextFormat* f) {
            const float h = std::max(21.f, text_h(s, f, pw - 8.f));
            text(s, f, px + 4.f, y, pw - 8.f, h + 4.f, col);
            y += h + 8.f;
        };
        para(T(T_CROP_ADVICE), 0xE6E6E6, g_f.value_wrap);
        para(T(T_CROP_OUT, {std::to_string(music_cover_out_side(side))}), kTextSoft, g_f.value_wrap);
        if (side < 512) para(T(T_CROP_SMALL), kYellow, g_f.value_wrap);
    }

    // ---- the Home: the suite's state in one look, one big button, the list of mods ----

    // A check mark (drawn: no font needed), its left end at x
    void check_mark(float x, float cy, uint32_t c) {
        line(x, cy, x + 5.f, cy + 5.f, c, 1.f, 2.4f);
        line(x + 4.2f, cy + 5.f, x + 14.f, cy - 6.f, c, 1.f, 2.4f);
    }

    // One line centred in the page (a check mark after it, before it in a right-to-left language); too long for the page: it
    // scrolls, never cut
    void centre_line(const std::wstring& s, float y, float h, uint32_t c, bool mark = false, bool busy = false) {
        const float avail = a.W - 120.f, extra = mark ? 26.f : busy ? 40.f : 0.f;
        const float tw = text_w(s, g_f.line);
        if (tw + extra > avail) {
            marquee(s, g_f.row, 60.f, y, avail, h, c, true, 0);
            return;
        }
        const bool rtl = rtl_text(s);
        const float x = (a.W - tw - extra) / 2;
        const float tx = rtl ? x + extra : x;
        text(s, g_f.line, tx, y, tw + 2.f, h, c);
        const float ex = rtl ? x : x + tw + 12.f;
        if (mark) check_mark(ex, y + h / 2, 0x6FD08C);
        if (busy) { spinner(ex, y + h / 2, c); a.animating = true; }
    }

    // A paragraph centred in the page, wrapped (never cut): its height
    float centre_wrap(const std::wstring& s, float y, uint32_t c) {
        const float w = std::min(a.W - 160.f, 760.f), x = (a.W - w) / 2;
        IDWriteTextLayout* l = layout(s, g_f.value_wrap, w, 10000.f);
        if (!l) return 0;
        l->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        DWRITE_TEXT_METRICS m{};
        l->GetMetrics(&m);
        rt->DrawTextLayout(D2D1::Point2F(x, y), l, B(c), D2D1_DRAW_TEXT_OPTIONS_NONE);
        l->Release();
        return m.height;
    }

    // The big button: the selected look of the game's rows, its word in capitals, as wide as the word needs
    void big_button(float cy, const std::wstring& label, Action act, bool enabled, bool busy = false) {
        const std::wstring u = upper(label);
        const float tw = text_w(u, g_f.big) + (busy ? 40.f : 0.f);
        const float w = std::min(a.W - 80.f, std::max(440.f, tw + 96.f)), h = 60.f;
        const D2D1_RECT_F r = D2D1::RectF(std::floor(a.W / 2 - w / 2), cy - h / 2, std::floor(a.W / 2 + w / 2), cy + h / 2);
        const bool hot = enabled && a.mouse.x >= 0 && hit_at(r);
        a.tour_r = r;
        row_shell(r, enabled, false, 12.f, !enabled);
        if (hot) rt->DrawRectangle(D2D1::RectF(r.left - 3.5f, r.top - 3.5f, r.right + 3.5f, r.bottom + 3.5f), B(0xFFFFFF, 0.55f), 1.f);
        const uint32_t tc = enabled ? kDark : kTextDim;
        if (tw > w - 40.f) marquee(u, g_f.row, r.left + 20.f, r.top, w - 40.f, h, tc, true, 0);
        else {
            text(u, g_f.big, r.left, r.top, w - (busy ? 40.f : 0.f), h, tc);
            if (busy) { spinner(r.left + (w - 40.f) / 2 + (tw - 40.f) / 2 + 14.f, cy, tc); a.animating = true; }
        }
        if (enabled) a.hits.push_back({r, act});
    }

    // The Home's "Start with Windows" box: a square (ticked when on) before its words, the whole line clicked; centred (what
    // it does: the line under it), words too long for the page scroll
    void startup_box(float y) {
        const std::wstring s = T(T_H_STARTUP);
        const float box = 20.f, gap = 12.f, avail = std::min(a.W - 120.f, 900.f) - box - gap;
        const float tw = std::min(text_w(s, g_f.drop_sub), avail), w = box + gap + tw, x = std::floor((a.W - w) / 2);
        const bool rtl = language_rtl();
        const float bx = rtl ? x + w - box : x, tx = rtl ? x : x + box + gap;
        const D2D1_RECT_F r = D2D1::RectF(x - 10.f, y, x + w + 10.f, y + 34.f);
        const bool hot = a.mouse.x >= 0 && hit_at(r);
        const D2D1_RECT_F b = D2D1::RectF(bx, y + 7.f, bx + box, y + 7.f + box);
        if (a.startup_on) fill(b, 0x1E6FD9);
        rt->DrawRectangle(D2D1::RectF(b.left + 0.5f, b.top + 0.5f, b.right - 0.5f, b.bottom - 0.5f), B(hot ? 0xFFFFFF : kLine, hot ? 0.9f : 0.8f), 1.2f);
        if (a.startup_on) check_mark(b.left + 3.f, b.top + box / 2, 0xFFFFFF);
        if (text_w(s, g_f.drop_sub) <= avail) text(s, g_f.drop_sub, tx, y, tw + 2.f, 34.f, hot ? 0xFFFFFF : kText);
        else marquee(s, g_f.row, tx, y, tw, 34.f, hot ? 0xFFFFFF : kText, true, 0);   // (drop_sub centres: the marquee's own)
        a.hits.push_back({r, A_STARTUP});
    }

    // A small link under the big button ("Choose mods >", "What's new >", "Play anyway >")
    void home_link(float cy, TextId id, Action act, float mid = -1.f) {
        const std::wstring s = T(id);
        const float tw = text_w(s, g_f.drop_sub), w = tw + 18.f, x = std::floor((mid < 0 ? a.W / 2 : mid) - w / 2);
        const D2D1_RECT_F r = D2D1::RectF(x - 10.f, cy - 16.f, x + w + 10.f, cy + 16.f);
        const bool hot = a.mouse.x >= 0 && hit_at(r);
        const uint32_t c = hot ? 0xFFFFFF : kBlue;
        const bool rtl = language_rtl();
        text(s, g_f.drop_sub, rtl ? x + 18.f : x, cy - 14.f, tw + 2.f, 28.f, c);
        chevron(rtl ? x + 5.f : x + tw + 12.f, cy + 1.f, rtl, c, 0.62f);
        if (hot) line(rtl ? x + 18.f : x, cy + 12.f, rtl ? x + 18.f + tw : x + tw, cy + 12.f, c, 0.8f);
        a.hits.push_back({r, act});
    }

    // The download / install of the Home: where it is, the bar under it
    void home_progress(float y) {
        const int step = a.up_progress.step.load();
        const float f = step == sf6up::Progress::Download ? a.up_progress.percent() / 100.f : step == sf6up::Progress::Install ? 1.f : 0.f;
        centre_line(progress_text() + L"  SF6 OVERDRIVE EDITION " + W8(a.up_check.latest), y, 30.f, kText, false, true);
        const float w = std::min(560.f, a.W - 160.f), x = std::floor((a.W - w) / 2), by = y + 44.f;
        fill(D2D1::RectF(x, by, x + w, by + 8.f), 0xFFFFFF, 0.10f);
        fill(D2D1::RectF(x, by, x + w * f, by + 8.f), 0x1E6FD9);
        rt->DrawRectangle(D2D1::RectF(x - 0.5f, by - 0.5f, x + w + 0.5f, by + 8.5f), B(kLine, 0.35f), 1.f);
    }

    // ---- pak_build.hpp: the Slots Loader's paks built by the Manager ----
    // Its sentence: while it waits for the game or builds, everywhere; how it ended, only after mods put in place (done_note) and
    // on the Home (the game not running: then the footer's own sentences say to restart it)
    // What the loader says it is doing, in words ("" when it says nothing valid: the percentage alone speaks)
    std::wstring pak_step_text(const PakBuildView& v) {
        switch (v.step) {
            case PakBuildView::Stages: return T(T_PAK_STEP_STAGES);
            case PakBuildView::ReadGame: return T(T_PAK_STEP_READ);
            case PakBuildView::Scan:
                return v.step_total ? T(T_PAK_STEP_SCAN, {std::to_string(v.step_done), std::to_string(v.step_total)}) : T(T_PAK_STEP_SCAN_PLAIN);
            case PakBuildView::Assign: return T(T_PAK_STEP_ASSIGN);
            case PakBuildView::Assemble: return T(T_PAK_STEP_ASSEMBLE);
            case PakBuildView::Check: return T(T_PAK_STEP_CHECK);
            case PakBuildView::Swatches: return T(T_PAK_STEP_SWATCHES);
            case PakBuildView::WritePak: return T(T_PAK_STEP_WRITE);
            default: return L"";
        }
    }
    bool pak_note(bool done_note, uint32_t* colour, std::wstring* out) {
        const PakBuildView v = pak_build_view();
        const bool after = (done_note || a.page == 4) && !a.game_running;
        switch (v.state) {
            case PakBuildView::Waiting: *out = T(T_PAK_WAITING); *colour = kYellow; return true;
            case PakBuildView::Building: {
                const std::wstring st = pak_step_text(v);
                *out = st.empty() ? T(T_PAK_BUILDING, {std::to_string(v.permille / 10)}) : st;
                *colour = kText;
                return true;
            }
            case PakBuildView::Done: if (!after) return false; *out = T(T_PAK_DONE); *colour = kYellow; return true;
            case PakBuildView::Failed: if (!after) return false; *out = T(T_PAK_FAILED); *colour = kYellow; return true;
            case PakBuildView::NoSpace: if (!after) return false; *out = T(T_PAK_DISK, {std::to_string(v.need_gb)}); *colour = kYellow; return true;
            default: return false;
        }
    }
    // The Home: the build's bar under its button while it runs (home_progress's bar)
    float home_pak(float y) {
        const PakBuildView v = pak_build_view();
        if (v.state != PakBuildView::Building) return 0.f;
        const float w = std::min(560.f, a.W - 160.f), x = std::floor((a.W - w) / 2), by = y + 12.f;
        fill(D2D1::RectF(x, by, x + w, by + 6.f), 0xFFFFFF, 0.10f);
        fill(D2D1::RectF(x, by, x + w * (v.permille / 1000.f), by + 6.f), 0x1E6FD9);
        rt->DrawRectangle(D2D1::RectF(x - 0.5f, by - 0.5f, x + w + 0.5f, by + 6.5f), B(kLine, 0.35f), 1.f);
        const std::wstring st = pak_step_text(v);
        if (st.empty()) return 24.f;
        centre_line(st, by + 6.f, 30.f, kTextSoft, false, false);   // the phase, under the bar
        return 54.f;
    }

    void home() {
        if (a.home_news) { home_news_view(); return; }
        const SuiteCheck& c = a.up_check;
        const float cx = a.W / 2;
        float y = a.H >= 660.f ? 100.f : 74.f;
        if (a.H >= 660.f) {   // a small window: the header's name is enough
            small_caps(T(T_TITLE), g_f.drop_title, 34.f, 26.f, cx, y, 0xFFFFFF, 2.0f, true);
            y += 60.f;
        }
        if (!a.game_dir.empty()) centre_line(T(T_HOME_GAME_FOUND), y, 30.f, kText, true);
        else centre_line(T(T_HOME_GAME_MISSING), y, 30.f, kYellow);
        y += 30.f;
        rule(cx - 170.f, y + 14.f, cx + 170.f, 0.45f);
        y += 34.f;
        // the suite's state: its line, the one button it calls for, the small links
        std::wstring state, button;
        uint32_t sc = kTextSoft;
        bool mark = false, enabled = true, busy = false, progress = false, l_choose = false, l_new = false, l_play = false;
        std::vector<std::pair<std::wstring, uint32_t>> more;   // wrapped paragraphs under it
        const bool can_start = !a.game_running && !game_starting(a);
        const std::wstring play = T(a.game_running ? T_GAME_RUNNING : game_starting(a) ? T_GAME_STARTING : T_HOME_PLAY);
        const std::vector<std::string> gone = suite_missing(c);
        auto say_missing = [&] {
            if (gone.empty()) return;
            more.push_back({T(T_HOME_LEFT_OUT, {home_names(a, gone)}), kYellow});
            if (c.manager) more.push_back({T(T_HOME_MANAGER_MISSING), kTextSoft});
        };
        if (a.home_wait) {
            state = T(T_HOME_CLOSE_GAME); sc = kYellow; button = T(T_HOME_WAITING); busy = true;
        } else if (a.up_busy == 2) {
            progress = true;
        } else if (a.game_dir.empty()) {
            button = T(T_HOME_PICK_GAME);
        } else if (a.home_done) {
            state = T(T_HOME_DONE, {a.home_version}); sc = kText; mark = true; button = play; enabled = can_start;
            if (!a.home_left.empty()) {
                std::string names;
                for (auto& n : a.home_left) names += (names.empty() ? "" : ", ") + n;
                more.push_back({T(T_HOME_LEFT_OUT, {names}), kYellow});
            }
        } else if (a.up_busy == 1 || c.state == SuiteCheck::NoGame) {
            state = T(T_HOME_CHECKING); button = T(T_HOME_BTN_INSTALL); enabled = false; busy = false;
        } else {
            switch (c.state) {
                case SuiteCheck::Failed: state = T(T_HOME_FAILED); sc = kYellow; button = T(T_HOME_TRY_AGAIN); break;
                case SuiteCheck::Off: state = T(T_HOME_OFF); button = T(T_HOME_CHECK); break;
                case SuiteCheck::NotInstalled: {
                    const HomePreview h = home_preview(a);
                    state = T(c.base_present ? T_HOME_WHAT_KEEP : T_HOME_WHAT, {c.latest, std::to_string(h.mods), home_mb(h.bytes)});
                    button = T(T_HOME_BTN_INSTALL);
                    enabled = h.zips > 0 && !a.installing;
                    l_choose = true;
                    break;
                }
                case SuiteCheck::Current:
                    if (home_can_add(a)) {
                        state = T(T_HOME_MISSING, {std::to_string(gone.size())}); sc = kYellow; button = T(T_HOME_BTN_INSTALL); enabled = !a.installing;
                        l_play = can_start;
                    } else {
                        state = T(T_HOME_CURRENT, {c.latest}); sc = kText; mark = true; button = play; enabled = can_start;
                    }
                    say_missing();
                    l_choose = !c.manager && ((c.has_base && !c.base_present) ||   // something the list can add, left out before or not
                                              std::any_of(c.packages.begin(), c.packages.end(), [](const SuitePackage& p) { return !p.present; }));
                    if (c.unversioned > 0) more.push_back({T(T_UP_OLD), kTextSoft});
                    if (c.has_base && !c.base_present) more.push_back({T(T_HOME_REF_MISSING), kYellow});
                    break;
                case SuiteCheck::Available:
                    state = T(T_HOME_AVAILABLE, {c.latest}); sc = kYellow; button = T(T_HOME_UPDATE); enabled = !a.installing;
                    l_new = !c.lines.empty();
                    l_play = can_start;
                    say_missing();
                    if (c.unversioned > 0) more.push_back({T(T_UP_OLD), kTextSoft});
                    if (c.has_base && !c.base_present) more.push_back({T(T_HOME_REF_MISSING), kYellow});
                    break;
                default: break;
            }
        }
        if (a.launch_failed) more.push_back({T(T_NOTE_LAUNCH_FAILED), kRed});
        if (progress) {
            home_progress(y);
            y += 96.f;
        } else {
            if (!state.empty()) {
                centre_line(state, y, 30.f, sc, mark, a.up_busy == 1 && !a.home_done && !a.home_wait);
                y += 36.f;
            }
            for (auto& m : more) y += centre_wrap(m.first, y, m.second) + 6.f;
            y += 14.f;
            big_button(y + 30.f, button, A_HOME_MAIN, enabled, busy);
            y += 60.f;
            y += home_pak(y + 20.f);   // pak_build.hpp
            if (l_choose && home_list_ready(a)) { home_link(y + 30.f, T_HOME_CHOOSE, A_HOME_CHOOSE); y += 44.f; }
            if (l_new) { home_link(y + 30.f, T_HOME_WHATS_NEW, A_HOME_NEWS); y += 44.f; }
            if (l_play) { home_link(y + 30.f, T_HOME_PLAY_ANYWAY, A_HOME_PLAY); y += 44.f; }
            if (a.home_done) {   // the Manager on this PC now; Start with Windows (checked by default)
                y += 18.f;
                if (a.home_on_pc) y += centre_wrap(T(T_HOME_ON_PC), y, kTextSoft) + 10.f;
                startup_box(y);
                y += 38.f;
                y += centre_wrap(T(T_NOTE_STARTUP), y, kTextDim) + 6.f;
            }
        }
        if (!progress) y += home_lost(y);   // the mods whose files are gone: a red line, Reinstall, Remove
        // an install that failed: the updater's own sentence, under it
        if (!a.up_fail.empty() && !progress) y += centre_wrap(marked(W8(up_fail_text(a))), y + 10.f, kRed) + 14.f;
        // files dropped: being read / placed, then what became of each
        if (!progress && (a.drop_pending || !a.drop_lines.empty())) {
            y += 14.f;
            if (a.drop_pending) { centre_line(T(a.installing ? T_SUB_INSTALLING : T_CAT_READING), y, 28.f, kTextSoft, false, true); y += 32.f; }
            for (auto& l : a.drop_lines) { centre_line(l.second, y, 28.f, l.first ? kText : kYellow, l.first); y += 32.f; }
        }
    }

    // The "What's new" screen of an update: the lines the release changes (old -> new)
    void home_news_view() {
        const SuiteCheck& c = a.up_check;
        const float cx = a.W / 2;
        float y = a.H >= 660.f ? 100.f : 74.f;
        small_caps(T(T_HOME_WHATS_NEW), g_f.drop_title, 34.f, 26.f, cx, y, 0xFFFFFF, 2.0f, true);
        y += 64.f;
        centre_line(T(T_HOME_AVAILABLE, {c.latest}), y, 30.f, kYellow);
        y += 44.f;
        for (auto& ln : c.lines) {
            if (y > a.H - 64.f) break;
            centre_line(W8(suite_line_text(ln, language())), y, 28.f, kText);
            y += 30.f;
        }
    }

    // ---- More > Hitbox Colours (hitbox_colours.hpp): the box kinds at the left (a small picture of the box, its name, its
    // colour's code and its fill opacity), the selected kind's panel at the right (the box as the game draws it, a gauge per
    // value, Reset) ----
    // A box as the Training Lab draws it: its outline solid, edge thick, its inside at the fill opacity
    void hb_box(const D2D1_RECT_F& r, const bc::Colour& c, float edge) {
        fill(r, c.rgb, std::min(c.alpha, 255u) / 255.f);
        rt->DrawRectangle(D2D1::RectF(r.left + edge / 2, r.top + edge / 2, r.right - edge / 2, r.bottom - edge / 2), B(c.rgb), edge);
    }
    // A chequered ground (what is drawn over it shows how opaque it is)
    void hb_chequer(const D2D1_RECT_F& r, float q, uint32_t dark, uint32_t light, float al = 1.f) {
        fill(r, dark, al);
        rt->PushAxisAlignedClip(r, D2D1_ANTIALIAS_MODE_ALIASED);
        for (int iy = 0; r.top + iy * q < r.bottom; ++iy)
            for (int ix = iy & 1; r.left + ix * q < r.right; ix += 2)
                fill(D2D1::RectF(r.left + ix * q, r.top + iy * q, r.left + (ix + 1) * q, r.top + (iy + 1) * q), light, al);
        rt->PopAxisAlignedClip();
    }
    // A gauge, in the value control's place: < track number >. The track is painted with what its values give (stops, left to
    // right; chequer: over a chequered ground), a knob stands at the value (least .. most). Its arrows and its track are hits of
    // the panel's row
    void hb_gauge(const D2D1_RECT_F& r, int row, int value, int least, int most, const std::wstring& shown, bool selected, bool enabled,
                  const D2D1_GRADIENT_STOP* stops, UINT32 count, bool chequer) {
        const float cy = (r.top + r.bottom) / 2, nw = 52.f, al = enabled ? 1.f : 0.4f;
        const uint32_t ac = selected ? kDark : 0xC4C4C4;
        const D2D1_RECT_F tr = D2D1::RectF(r.left + 34.f, cy - 4.f, r.right - 34.f - nw, cy + 4.f);
        a.hb_track[row] = tr;
        if (enabled) {
            chevron(r.left + 12.f, cy, true, ac);
            chevron(r.right - 12.f, cy, false, ac);
            a.hits.push_back({D2D1::RectF(r.left, r.top, r.left + 30.f, r.bottom), A_LEFT, row, true});
            a.hits.push_back({D2D1::RectF(r.right - 30.f, r.top, r.right, r.bottom), A_RIGHT, row, true});
            a.hits.push_back({D2D1::RectF(tr.left - 4.f, r.top, tr.right + 4.f, r.bottom), A_HB_GAUGE, row, true});
        }
        if (chequer) hb_chequer(tr, 4.f, 0x15161B, 0x4A4D57, al);
        ID2D1LinearGradientBrush* g = nullptr;
        ID2D1GradientStopCollection* st = nullptr;
        rt->CreateGradientStopCollection(stops, count, &st);
        if (st) rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(tr.left, cy), D2D1::Point2F(tr.right, cy)), st, &g);
        if (g) { g->SetOpacity(al); rt->FillRectangle(tr, g); }
        release(g);
        release(st);
        rt->DrawRectangle(D2D1::RectF(tr.left - 0.5f, tr.top - 0.5f, tr.right + 0.5f, tr.bottom + 0.5f), B(selected ? kDark : 0xFFFFFF, (selected ? 0.6f : 0.32f) * al), 1.f);
        // the knob: a light bar with a dark edge (dark with a light edge on the selected row)
        const float kx = std::round(tr.left + (tr.right - tr.left) * (value - least) / (float)std::max(1, most - least));
        fill(D2D1::RectF(kx - 3.f, cy - 10.f, kx + 3.f, cy + 10.f), selected ? 0xFFFFFF : 0x101116, al);
        fill(D2D1::RectF(kx - 2.f, cy - 9.f, kx + 2.f, cy + 9.f), selected ? kDark : 0xFFFFFF, al);
        if (IDWriteTextLayout* l = layout(shown, g_f.cat, nw, r.bottom - r.top)) {
            l->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
            rt->DrawTextLayout(D2D1::Point2F(tr.right + 2.f, r.top), l, B(selected ? kDark : kText, al), D2D1_DRAW_TEXT_OPTIONS_CLIP);
            l->Release();
        }
    }

    void hitbox_page() {
        const float x0 = 36.f, top = 112.f, bottom = a.H - 100.f;
        const float rw = std::floor((a.W - 72.f) * 0.47f), rh = 38.f, gap = 4.f;
        const bool can = hb_editable(a);
        // ---- the list: one row per box kind ----
        a.list_rect = D2D1::RectF(x0, top, x0 + rw, bottom);
        a.hb_view = bottom - top;
        a.hb_h = bc::kCount * (rh + gap) - gap;
        a.hb_scroll = std::max(0.f, std::min(a.hb_scroll, std::max(0.f, a.hb_h - a.hb_view)));
        const D2D1_RECT_F view = D2D1::RectF(x0 - 4.f, top - 2.f, x0 + rw + 4.f, bottom);
        Fade fd = push_fade(view, 0.f, 0.f, a.hb_h > a.hb_scroll + a.hb_view + 1.f ? 24.f : 0.f);
        const size_t hits0 = a.hits.size();
        float y = top - a.hb_scroll;
        for (int i = 0; i < bc::kCount; ++i, y += rh + gap) {
            if (y + rh < top - 2.f || y > bottom) continue;
            const int k = kHbOrder[i];
            const bc::Colour& c = a.hb.table.c[k];
            const bool held = i == a.hb_sel && a.hb_panel;   // the cursor is in its panel: the row keeps the blue bar only
            const bool sel = i == a.hb_sel && !held;
            const D2D1_RECT_F r = D2D1::RectF(x0, y, x0 + rw, y + rh);
            row_shell(r, sel, !sel && a.mouse.x >= 0 && hit_at(r));
            if (held) fill(D2D1::RectF(r.left, r.top + 9.f, r.left + 5.f, r.bottom), kBar);
            a.hits.push_back({r, A_ROW, i, false});
            const D2D1_RECT_F sw = D2D1::RectF(x0 + 18.f, y + 9.f, x0 + 50.f, y + rh - 9.f);
            fill(sw, 0x101116);
            hb_box(sw, c, (float)hb_line(a.hb, k));
            // at the right: the colour's code and the fill opacity (dim while the kind is at its default)
            wchar_t code[16];
            swprintf(code, 16, L"#%06X", c.rgb & 0xFFFFFF);
            const std::wstring pct = T(T_HB_PERCENT, {std::to_string(hb_alpha_to_percent(c.alpha))});
            const uint32_t vc = sel ? kDark : a.hb.table.is_default(k) || !can ? kTextDim : kText;
            const float pw = 54.f, cw = 76.f, vx = r.right - 14.f - pw - cw;
            text(code, g_f.cat, vx, y, cw, rh, vc);
            if (IDWriteTextLayout* l = layout(pct, g_f.cat, pw, rh)) {
                l->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
                rt->DrawTextLayout(D2D1::Point2F(vx + cw, y), l, B(vc), D2D1_DRAW_TEXT_OPTIONS_CLIP);
                l->Release();
            }
            marquee(T(kHbNames[k]), g_f.row, x0 + 62.f, y, vx - 14.f - (x0 + 62.f), rh, sel ? kDark : can ? kText : kTextDim, sel, 0);
        }
        pop_fade(fd);
        for (size_t i = hits0; i < a.hits.size();) {   // a row is a hit only where it shows
            D2D1_RECT_F& hr = a.hits[i].r;
            hr.top = std::max(hr.top, top);
            hr.bottom = std::min(hr.bottom, bottom);
            if (hr.bottom <= hr.top) a.hits.erase(a.hits.begin() + i);
            else ++i;
        }
        if (a.hb_h > a.hb_view + 1.f) {   // the game's thin blue bar
            const float bx = x0 + rw + 8.f;
            fill(D2D1::RectF(bx, top, bx + 3.f, bottom), 0xFFFFFF, 0.08f);
            const float th = std::max(30.f, a.hb_view * a.hb_view / a.hb_h);
            const float ty = top + (a.hb_view - th) * (a.hb_scroll / (a.hb_h - a.hb_view));
            fill(D2D1::RectF(bx, ty, bx + 3.f, ty + th), 0x1E6FD9);
        }

        // ---- the panel: the selected kind ----
        const int k = hb_kind(a);
        const bc::Colour& c = a.hb.table.c[k];
        const float px = x0 + rw + 40.f, pr = a.W - 36.f, prh = 40.f, pgap = 6.f;
        a.panel_rect = D2D1::RectF(px, top, pr, bottom);
        panel_band(px, pr, top, T(kHbNames[k]));
        y = top + 40.f;
        {   // the box as the game draws it (its outline at its thickness), on a chequered ground; as high as the window leaves room for
            const float rows_h = HB_ROWS * (prh + pgap) + 12.f;
            const float bh = std::max(40.f, std::min(132.f, bottom - y - rows_h));
            const D2D1_RECT_F box = D2D1::RectF(px + 2.f, y, pr - 2.f, y + bh);
            hb_chequer(box, 14.f, 0x131418, 0x24262D);
            const float mx = std::floor((box.right - box.left) * 0.24f), my = std::floor(bh * 0.2f);
            hb_box(D2D1::RectF(box.left + mx, box.top + my, box.right - mx, box.bottom - my), c, (float)hb_line(a.hb, k));
            rt->DrawRectangle(D2D1::RectF(box.left + 0.5f, box.top + 0.5f, box.right - 0.5f, box.bottom - 0.5f), B(0xFFFFFF, 0.20f), 1.f);
            y += bh + 12.f;
        }
        const float vw = std::min(300.f, (pr - px) * 0.58f);
        const int h = a.hb_hsv[k][0], s = a.hb_hsv[k][1], v = a.hb_hsv[k][2];
        for (int row = 0; row < HB_ROWS; ++row, y += prh + pgap) {
            const bool sel = a.hb_panel && a.hb_row == row;
            const D2D1_RECT_F r = D2D1::RectF(px, y, pr, y + prh);
            if (row == HB_RESET) {   // the action: its word, a chevron (dim while there is nothing to put back)
                const bool on = can && !a.hb.table.is_default(k);
                row_shell(r, sel, !sel && on && a.mouse.x >= 0 && hit_at(r));
                if (can) a.hits.push_back({r, A_ROW, row, true});
                const uint32_t lc = sel ? kDark : on ? kText : kTextDim;
                marquee(T(T_HB_RESET), g_f.row, px + 18.f, y, pr - px - 80.f, prh, lc, sel, 0);
                chevron(r.right - 26.f, y + prh / 2, false, lc, 0.8f);
                continue;
            }
            row_shell(r, sel, !sel && can && a.mouse.x >= 0 && hit_at(r));
            if (can) a.hits.push_back({r, A_ROW, row, true});
            const TextId label = row == HB_HUE ? T_HB_HUE : row == HB_SAT ? T_HB_SATURATION : row == HB_VAL ? T_HB_BRIGHTNESS : row == HB_ALPHA ? T_HB_OPACITY : T_HB_LINE;
            marquee(T(label), g_f.row, px + 18.f, y, pr - px - vw - 36.f, prh, sel ? kDark : can ? kText : kTextDim, sel, 0);
            const D2D1_RECT_F vr = D2D1::RectF(r.right - 6.f - vw, y, r.right - 6.f, y + prh);
            D2D1_GRADIENT_STOP st[7];
            UINT32 n = 2;
            if (row == HB_HUE) {
                n = 7;
                for (int i = 0; i < 7; ++i) st[i] = {i / 6.f, rgb(hb_hsv_to_rgb(i * 60, 100, 100))};
            } else if (row == HB_SAT) {
                st[0] = {0.f, rgb(hb_hsv_to_rgb(h, 0, v))};
                st[1] = {1.f, rgb(hb_hsv_to_rgb(h, 100, v))};
            } else if (row == HB_VAL) {
                st[0] = {0.f, rgb(0x000000)};
                st[1] = {1.f, rgb(hb_hsv_to_rgb(h, s, 100))};
            } else if (row == HB_ALPHA) {
                st[0] = {0.f, rgb(c.rgb, 0.f)};
                st[1] = {1.f, rgb(c.rgb, 1.f)};
            } else {   // the outline: the colour it is drawn in
                st[0] = {0.f, rgb(c.rgb)};
                st[1] = {1.f, rgb(c.rgb)};
            }
            const int val = hb_value(a, row);
            const std::wstring shown = row == HB_ALPHA ? T(T_HB_PERCENT, {std::to_string(val)}) : row == HB_LINE ? T(T_HB_PX, {std::to_string(val)}) : std::to_wstring(val);
            hb_gauge(vr, row, val, hb_min(row), hb_max(row), shown, sel, can, st, n, row == HB_ALPHA);
        }
    }

    // ---- the More page (the gear): the other pages, and "Check for updates" ----
    void more_page() {
        const float cx = a.W / 2;
        float y = a.H >= 660.f ? 100.f : 74.f;
        small_caps(T(T_MORE), g_f.drop_title, 34.f, 26.f, cx, y, 0xFFFFFF, 2.0f, true);
        y += 70.f;
        const float w = std::min(560.f, a.W - 120.f), h = 52.f, x = std::floor(cx - w / 2);
        const TextId ids[MORE_ROWS] = { T_TAB_CRASH, T_TAB_OPTIONS, T_HB_TITLE, T_TRAY_CHECK, T_TOUR_AGAIN, T_V_UNINSTALL };
        for (int i = 0; i < MORE_ROWS; ++i) {
            const D2D1_RECT_F r = D2D1::RectF(x, y, x + w, y + h);
            const bool hot = a.mouse.x >= 0 && hit_at(r), sel = a.more_sel == i;
            row_shell(r, sel || hot, false, 9.f);
            const bool rtl = language_rtl();
            const uint32_t tc = sel || hot ? kDark : kText;
            const std::wstring s = T(ids[i]);
            if (text_w(s, g_f.row) > w - 90.f) marquee(s, g_f.row, r.left + 24.f, r.top, w - 90.f, h, tc, true, 0);
            else text(s, g_f.row, rtl ? r.left + 66.f : r.left + 24.f, r.top, w - 90.f, h, tc);
            const bool busy = i == MORE_CHECK && a.up_busy == 1 && a.check_asked;
            if (busy) { spinner(rtl ? r.left + 30.f : r.right - 30.f, r.top + h / 2, tc); a.animating = true; }
            else chevron(rtl ? r.left + 26.f : r.right - 26.f, r.top + h / 2, rtl, tc, 0.8f);
            // a crash of today waits to be reported; a version of the Manager itself waits in Options
            if ((i == MORE_CRASH && a.crash.has_dump && !a.crash.steam_exit && a.crash.dump_age_h < 24) || (i == MORE_OPTIONS && a.self_check.state == SelfCheck::Available))
                fill(D2D1::RectF(rtl ? r.left + 56.f : r.right - 66.f, r.top + h / 2 - 3.f, (rtl ? r.left + 56.f : r.right - 66.f) + 7.f, r.top + h / 2 + 4.f),
                     i == MORE_CRASH ? kRed : kYellow);
            a.hits.push_back({r, A_MORE_ROW, i});
            y += h + 10.f;
        }
        y += 16.f;
        if (a.check_asked && a.up_busy == 1) centre_line(T(T_UP_CHECKING), y, 30.f, kTextSoft);
        else if (a.more_msg.id != T__COUNT) centre_line(T(a.more_msg), y, 30.f, a.more_err ? kYellow : kText, !a.more_err);
    }

    // ======================= the Help section: the player's guide (guide.hpp), drawn with the Manager's own rows, bands and keys =======================
    // The page is laid out left to right in "content" x (hc_x0, hc_w); a right-to-left language mirrors every rect (hrc) and its texts read right to left.
    float hc_x0 = 0, hc_w = 0, hv_top = 0, hv_bot = 0;   // hv_*: the visible band: nothing outside it is a hit
    bool hc_rtl = false;
    D2D1_RECT_F hrc(float l, float t, float r, float b) const {
        if (!hc_rtl) return D2D1::RectF(l, t, r, b);
        return D2D1::RectF(hc_x0 + hc_w - (r - hc_x0), t, hc_x0 + hc_w - (l - hc_x0), b);
    }
    bool hvis(float t, float b) const { return b >= hv_top && t <= hv_bot; }
    bool hhot(const D2D1_RECT_F& r) { return a.mouse.x >= 0 && hit_at(r) && a.mouse.y >= hv_top && a.mouse.y < hv_bot; }
    void hhit(D2D1_RECT_F r, Action act, int item) {
        r.top = std::max(r.top, hv_top);
        r.bottom = std::min(r.bottom, hv_bot);
        if (r.bottom > r.top && r.right > r.left) a.hits.push_back({r, act, item});
    }
    static std::wstring help_plain(const std::string& s) {   // a marked text without its marks and box paddings
        std::wstring w = guide::plain_text(s);
        w.erase(std::remove(w.begin(), w.end(), L'\u2009'), w.end());
        return w;
    }
    std::wstring help_text(const std::string& s) const { return hc_rtl ? marked(help_plain(s)) : help_plain(s); }   // a plain line
    void help_text_at(const std::wstring& s, IDWriteTextFormat* f, float l, float y, float w, float h, uint32_t c) {
        const D2D1_RECT_F r = hrc(l, y, l + w, y + h);
        IDWriteTextLayout* lay = layout(s, f, r.right - r.left, h);
        if (!lay) return;
        if (hc_rtl) lay->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);   // right to left: the paragraph hugs the right edge of its column
        rt->DrawTextLayout(D2D1::Point2F(r.left, r.top), lay, B(c), D2D1_DRAW_TEXT_OPTIONS_CLIP);
        lay->Release();
    }

    // A marked text: bold, the game's words and the buttons in boxes, links in blue. Returns its height; measure: nothing drawn or registered.
    float rich(const std::string& src, IDWriteTextFormat* f, float l, float y, float w, uint32_t col, bool boxes = true, bool measure = false,
               bool semibold = false) {
        guide::Rich r = guide::parse_marks(src, a.help_ps);
        if (hc_rtl) {
            r.text.insert(r.text.begin(), L'\u200F');
            for (guide::Span& sp : r.spans) ++sp.from;
        }
        const D2D1_RECT_F box = hrc(l, y, l + w, y + 1.f);
        IDWriteTextLayout* lay = layout(r.text, f, w, 100000.f);
        if (!lay) return 0;
        DWRITE_TEXT_METRICS m{};
        lay->GetMetrics(&m);
        const float h = std::max(m.height, 1.f);
        if (hc_rtl) lay->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);   // right to left: the paragraph hugs the right edge of its column
        if (measure) { lay->Release(); return h; }
        const float x = box.left;
        const bool visible = hvis(y, y + h);
        ID2D1SolidColorBrush *white = nullptr, *blue = nullptr;
        if (visible) {
            rt->CreateSolidColorBrush(rgb(0xFFFFFF), &white);
            rt->CreateSolidColorBrush(rgb(kBlue), &blue);
        }
        if (semibold && !r.text.empty()) lay->SetFontWeight(DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_TEXT_RANGE{0, (UINT32)r.text.size()});
        auto rects = [&](const guide::Span& sp) {
            std::vector<D2D1_RECT_F> v;
            UINT32 n = 0;
            lay->HitTestTextRange((UINT32)sp.from, (UINT32)sp.len, x, y, nullptr, 0, &n);
            std::vector<DWRITE_HIT_TEST_METRICS> hm(n);
            if (n && SUCCEEDED(lay->HitTestTextRange((UINT32)sp.from, (UINT32)sp.len, x, y, hm.data(), n, &n)))
                for (UINT32 i = 0; i < n; ++i) v.push_back(D2D1::RectF(hm[i].left, hm[i].top, hm[i].left + hm[i].width, hm[i].top + hm[i].height));
            return v;
        };
        for (const guide::Span& sp : r.spans) {
            const DWRITE_TEXT_RANGE tr{(UINT32)sp.from, (UINT32)sp.len};
            switch (sp.kind) {
                case guide::Mark::Bold: lay->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, tr); break;
                case guide::Mark::Term: case guide::Mark::Key:
                    lay->SetFontWeight(DWRITE_FONT_WEIGHT_SEMI_BOLD, tr);
                    if (white && boxes) lay->SetDrawingEffect(white, tr);
                    break;
                case guide::Mark::Pad:
                    lay->SetFontWeight(DWRITE_FONT_WEIGHT_SEMI_BOLD, tr);
                    if (blue) lay->SetDrawingEffect(blue, tr);
                    break;
                case guide::Mark::Link:
                    lay->SetUnderline(TRUE, tr);
                    if (blue) lay->SetDrawingEffect(blue, tr);
                    break;
            }
        }
        // behind the text: the boxes of the words and buttons; the link the keys are on
        for (const guide::Span& sp : r.spans) {
            if (sp.kind == guide::Mark::Link) {
                const std::vector<D2D1_RECT_F> v = rects(sp);
                if (v.empty()) continue;
                D2D1_RECT_F u = v[0];
                for (const D2D1_RECT_F& q : v) { u.left = std::min(u.left, q.left); u.top = std::min(u.top, q.top); u.right = std::max(u.right, q.right); u.bottom = std::max(u.bottom, q.bottom); }
                const int idx = (int)a.help_t.size();
                a.help_t.push_back({u, sp.target});
                for (const D2D1_RECT_F& q : v) {
                    if (visible && idx == a.help_focus) {
                        const D2D1_RECT_F fr = D2D1::RectF(q.left - 2.f, q.top + 1.f, q.right + 2.f, q.bottom - 1.f);
                        rt->FillRoundedRectangle(D2D1::RoundedRect(fr, 3.f, 3.f), B(kYellow, 0.20f));
                        rt->DrawRoundedRectangle(D2D1::RoundedRect(fr, 3.f, 3.f), B(kYellow), 1.4f);
                    }
                    if (visible) hhit(q, A_HELP_LINK, idx);
                }
                continue;
            }
            if (!visible || !boxes || (sp.kind != guide::Mark::Term && sp.kind != guide::Mark::Key && sp.kind != guide::Mark::Pad)) continue;
            for (const D2D1_RECT_F& q : rects(sp)) {
                if (q.right - q.left < 9.f) continue;   // only the thin space of a box left at the end of a line
                const D2D1_RECT_F bx = D2D1::RectF(q.left + 1.f, q.top + 2.f, q.right - 1.f, q.bottom - 1.5f);
                const float rad = sp.kind == guide::Mark::Pad && sp.len <= 5 ? (bx.bottom - bx.top) / 2 : 3.f;
                rt->FillRoundedRectangle(D2D1::RoundedRect(bx, rad, rad), B(sp.kind == guide::Mark::Pad ? 0x16233D : 0x2A2D3A));
                rt->DrawRoundedRectangle(D2D1::RoundedRect(bx, rad, rad), B(sp.kind == guide::Mark::Pad ? kBlue : 0x6E7390, 0.9f), 1.f);
            }
        }
        if (visible) rt->DrawTextLayout(D2D1::Point2F(x, y), lay, B(col), D2D1_DRAW_TEXT_OPTIONS_CLIP);
        release(white);
        release(blue);
        lay->Release();
        return h;
    }

    // A picture of the guide: its size from the pack (the layout never moves), its pixels from guide_pics (downloaded on demand, checked,
    // cached); the bitmap of this target is made once the bytes are there. state: guide::PicState as an int while not decoded.
    App::HelpPic& help_pic(const std::string& id) {
        auto it = a.help_pics.find(id);
        if (it == a.help_pics.end()) {
            if (a.help_pics.size() > 48) {   // a grid of cards shows a dozen; the cache is the disk's (guide_pics), this one only keeps the bitmaps
                for (auto& kv : a.help_pics) release(kv.second.bmp);
                a.help_pics.clear();
            }
            App::HelpPic p;
            guide::PictureInfo info;
            if (guide::picture_info(id, info)) { p.w = info.w; p.h = info.h; }
            it = a.help_pics.emplace(id, std::move(p)).first;
        }
        App::HelpPic& p = it->second;
        if (p.ok && p.bmp && p.owner != rt) { release(p.bmp); p.ok = false; }   // another target: the bytes come from the disk cache again
        if (!p.ok && p.w > 0) {
            std::string jpeg;
            p.state = (int)guide::picture_get(id, &jpeg);
            if (p.state == (int)guide::PicState::Ready) {
                int w = 0, h = 0;
                if (guide::decode_picture(jpeg, w, h, p.px)) { p.bw = w; p.bh = h; p.ok = true; }
                else p.state = (int)guide::PicState::Failed;
            }
            if (p.state == (int)guide::PicState::Loading) a.animating = true;
        }
        if (p.ok && (!p.bmp || p.owner != rt)) {
            release(p.bmp);
            rt->CreateBitmap(D2D1::SizeU((UINT32)p.bw, (UINT32)p.bh), p.px.data(), (UINT32)p.bw * 4,
                             D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), &p.bmp);
            p.owner = rt;
            p.px.clear();
            p.px.shrink_to_fit();   // the bitmap holds the pixels now (a grid of thumbnails would keep 3.7 MB each otherwise)
            if (!p.bmp) p.ok = false;
        }
        return p;
    }

    // The frame of a picture that is not there (yet): its place and aspect ratio, the picture's description, and where it stands
    void help_placeholder(const D2D1_RECT_F& r, const std::wstring& alt, int state, bool rtl_text_frame) {
        fill(r, 0x131418, 0.95f);
        rt->DrawRectangle(D2D1::RectF(r.left + 0.5f, r.top + 0.5f, r.right - 0.5f, r.bottom - 0.5f), B(kRowEdge, 0.8f), 1.f);
        const float w = r.right - r.left - 32.f;
        const bool wait = state == (int)guide::PicState::Loading;
        const std::wstring st = T(wait ? T_HELP_PIC_WAIT : T_HELP_PIC_NONE);
        const float sh = text_h(st, g_f.value_wrap, w - (wait ? 40.f : 0.f));
        const float ah = std::min(alt.empty() ? 0.f : text_h(alt, g_f.sub_wrap, w), std::max(0.f, r.bottom - r.top - 32.f - sh - 12.f));
        const float top = r.top + std::max(16.f, ((r.bottom - r.top) - (ah + (ah > 0 ? 12.f : 0.f) + sh)) / 2);
        if (ah > 0) text(alt, g_f.sub_wrap, r.left + 16.f, top, w, ah, kTextSoft);
        const float sy = top + ah + (ah > 0 ? 12.f : 0.f);
        if (wait) { spinner(r.left + 16.f, sy + sh / 2, kBlue); a.animating = true; }
        text(st, g_f.value_wrap, r.left + 16.f + (wait ? 40.f : 0.f), sy, w - (wait ? 40.f : 0.f), sh + 4.f, wait ? kBlue : kYellow);
        (void)rtl_text_frame;
    }

    // ---- the Help's shared pieces ----
    // A target the keys move between, registered in reading order (the same each paint). It takes the focus a key / Back asked for ("*": the first card)
    int help_reg(const D2D1_RECT_F& r, const std::string& url, bool card) {
        const int idx = (int)a.help_t.size();
        a.help_t.push_back({r, url});
        if (!a.help_want.empty() && ((card && a.help_want == "*") || a.help_want == url)) { a.help_reveal = a.help_want != "*"; a.help_focus = idx; a.help_want.clear(); }   // the default focus (first card) never scrolls the hero away
        return idx;
    }

    static std::wstring help_num(int n) {
        wchar_t b[8];
        swprintf(b, 8, L"%02d", n);
        return b;
    }

    void text_mid(const std::wstring& s, IDWriteTextFormat* f, const D2D1_RECT_F& r, uint32_t c, float al = 1.f) {
        IDWriteTextLayout* l = layout(s, f, r.right - r.left, r.bottom - r.top);
        if (!l) return;
        l->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        l->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        rt->DrawTextLayout(D2D1::Point2F(r.left, r.top), l, B(c, al), D2D1_DRAW_TEXT_OPTIONS_CLIP);
        l->Release();
    }

    // A picture's thumbnail, cropped to the frame's shape. The frame (and a faint number) is there before the picture comes: nothing moves.
    void help_thumb(const D2D1_RECT_F& r, const std::string& pic_id, const std::wstring& badge) {
        if (pic_id.empty()) {   // no picture at all: a styled panel (accent streaks, the big number), never an empty grey frame
            fill(r, 0x121A3A);
            rt->PushAxisAlignedClip(r, D2D1_ANTIALIAS_MODE_ALIASED);
            const float w = r.right - r.left, h = r.bottom - r.top;
            struct St { float x0, x1, c; uint32_t col; float al; };
            const St sk[] = { {0.30f, 0.52f, 0.0f, kBar, 0.40f}, {0.50f, 0.64f, 0.0f, kBlue, 0.26f}, {0.62f, 0.84f, 0.0f, 0x7B5CF0, 0.28f}, {0.82f, 0.92f, 0.0f, kYellow, 0.30f} };
            for (const St& q : sk) {
                ID2D1PathGeometry* g = poly({D2D1::Point2F(r.left + w * (q.x0 + 0.25f), r.top), D2D1::Point2F(r.left + w * (q.x1 + 0.25f), r.top),
                                             D2D1::Point2F(r.left + w * (q.x1 - 0.20f), r.bottom), D2D1::Point2F(r.left + w * (q.x0 - 0.20f), r.bottom)});
                rt->FillGeometry(g, B(q.col, q.al));
                release(g);
            }
            (void)h;
            rt->PopAxisAlignedClip();
            if (!badge.empty()) text_mid(badge, g_f.num, r, kBlue, 0.55f);
            return;
        }
        fill(r, 0x0E1016);
        App::HelpPic* hp = pic_id.empty() ? nullptr : &help_pic(pic_id);
        if (hp && hp->bmp && hp->bw > 0 && hp->bh > 0) {
            const float rw = r.right - r.left, rh = r.bottom - r.top, sw = (float)hp->bw, sh = (float)hp->bh;
            float cw = sw, ch = sw * rh / rw;
            if (ch > sh) { ch = sh; cw = sh * rw / rh; }
            const D2D1_RECT_F src = D2D1::RectF((sw - cw) / 2, (sh - ch) / 2, (sw + cw) / 2, (sh + ch) / 2);
            rt->DrawBitmap(hp->bmp, r, 1.f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, &src);
            return;
        }
        if (!badge.empty()) text_mid(badge, g_f.num, r, 0x2A3350);
        if (hp && hp->state == (int)guide::PicState::Loading) spinner((r.left + r.right) / 2, (r.top + r.bottom) / 2 + 34.f, kBlue);
    }

    struct HCard { std::string url, pic; std::wstring num, title, text, tag; bool chap = false; };

    // The cards of a grid, as many columns as the width allows (each at least minw wide), every card of a row as tall as the tallest of it. A card:
    // its picture on top, then (a chapter) the big number and the title, the short text, the tag. Never squeezed nor cut: the texts wrap.
    float help_cards(float y, const std::vector<HCard>& cs, float minw) {
        const float gap = 18.f, pad = 14.f;
        if (cs.empty()) return y;
        const int cols = std::max(1, (int)std::floor((hc_w + gap) / (minw + gap)));   // a lone card keeps the column width (never a full-width one)
        const float cw = std::floor((hc_w - (cols - 1) * gap) / cols), pic_h = std::floor(cw * 9.f / 16.f);
        for (size_t i0 = 0; i0 < cs.size(); i0 += cols) {
            const size_t i1 = std::min(cs.size(), i0 + cols);
            std::vector<float> line1(i1 - i0), texth(i1 - i0);
            float rowh = 0.f;
            for (size_t k = i0; k < i1; ++k) {
                const HCard& c = cs[k];
                const float numw = c.chap ? 66.f : 0.f, tw = cw - 2 * pad - numw;
                const float th = text_h(c.title, g_f.ctitle, tw);
                line1[k - i0] = c.chap ? std::max(th, 46.f) : th;
                texth[k - i0] = c.text.empty() ? 0.f : text_h(c.text, g_f.sub_wrap, cw - 2 * pad);
                const float h = pic_h + pad + line1[k - i0] + (texth[k - i0] > 0 ? 6.f + texth[k - i0] : 0.f) + (c.tag.empty() ? 0.f : 8.f + 20.f) + pad;
                rowh = std::max(rowh, h);
            }
            for (size_t k = i0; k < i1; ++k) {
                const HCard& c = cs[k];
                const float x = hc_x0 + float(k - i0) * (cw + gap);
                const D2D1_RECT_F r = hrc(x, y, x + cw, y + rowh);
                const int idx = help_reg(r, c.url, true);
                if (!hvis(y, y + rowh)) continue;
                const bool foc = idx == a.help_focus, hot = !foc && hhot(r);
                row_shell(r, foc, hot, 1.f);
                help_thumb(hrc(x + 1.f, y + 1.f, x + cw - 1.f, y + 1.f + pic_h), c.pic, (c.chap || c.pic.empty()) ? c.num : std::wstring());
                if (!c.chap && !c.num.empty() && !c.pic.empty()) {   // a page's number, in a corner of its picture
                    const float bw = text_w(c.num, g_f.cat) + 16.f;
                    const D2D1_RECT_F b = hrc(x + 8.f, y + 8.f, x + 8.f + bw, y + 32.f);
                    fill(b, 0x000000, 0.7f);
                    text_mid(c.num, g_f.cat, b, kBlue);
                }
                float ty = y + pic_h + pad;
                const float numw = c.chap ? 66.f : 0.f, tw = cw - 2 * pad - numw, th = text_h(c.title, g_f.ctitle, tw);
                if (c.chap) help_text_at(c.num, g_f.num, x + pad, ty - 4.f, numw, 54.f, foc ? kBlueDeep : kBlue);
                help_text_at(c.title, g_f.ctitle, x + pad + numw, ty + (line1[k - i0] - th) / 2, tw, th + 4.f, foc ? kDark : 0xFFFFFF);
                ty += line1[k - i0];
                if (texth[k - i0] > 0) { ty += 6.f; help_text_at(c.text, g_f.sub_wrap, x + pad, ty, cw - 2 * pad, texth[k - i0] + 4.f, foc ? 0x3A3E48 : kTextSoft); }
                if (!c.tag.empty()) help_text_at(c.tag, g_f.cat, x + pad, y + rowh - pad - 20.f, cw - 2 * pad, 22.f, foc ? kBlueDeep : kTextDim);
                hhit(r, A_HELP_LINK, idx);
            }
            y += rowh + gap;
        }
        return y;
    }

    std::string help_fmt(const char* key, int n1, int n2 = 0) const {   // the guide's "Page %1 of %2" / "Pages: %d"
        std::string s = a.help.word(key);
        auto put = [&](const char* tok, int v) { const size_t p = s.find(tok); if (p != std::string::npos) s.replace(p, strlen(tok), std::to_string(v)); };
        if (s.find("%1") != std::string::npos) { put("%1", n1); put("%2", n2); }
        else { put("%d", n1); put("%s", n1); }
        return s;
    }

    // The fixed row under the header (chapter and page): a visible Back, the breadcrumb (links by mouse), the page count at the end
    void help_crumbs(float y, const std::wstring& count) {
        const float s_top = hv_top, s_bot = hv_bot;
        hv_top = 0.f; hv_bot = a.H;
        const float h = 34.f;
        const std::wstring bl = T(T_H_BACK);
        const float bw = text_w(bl, g_f.band) + 54.f;
        {
            const D2D1_RECT_F br = hrc(hc_x0, y, hc_x0 + bw, y + h);
            const int idx = help_reg(br, "@back", false);
            const bool foc = idx == a.help_focus, hot = !foc && hhot(br);
            row_shell(br, foc, hot, 6.f);
            chevron(hc_rtl ? br.right - 16.f : br.left + 16.f, y + h / 2, !hc_rtl, foc ? kDark : 0xE4E4E4, 0.75f);
            help_text_at(bl, g_f.band, hc_x0 + 32.f, y, bw - 40.f, h, foc ? kDark : kText);
            hhit(br, A_HELP_LINK, idx);
        }
        const bool page = a.help_level == 2;
        const guide::Chapter& chap = a.help.chapters[std::min(a.help_ch, (int)a.help.chapters.size() - 1)];
        struct Crumb { std::wstring t; std::string url; };
        std::vector<Crumb> cr;
        cr.push_back({W8(a.help.word("home")), "#top"});
        cr.push_back({help_text(chap.title), page ? "#" + chap.id : std::string()});
        if (page) cr.push_back({help_text(a.help.pages[a.help_page].title), std::string()});
        const float cnt_w = count.empty() ? 0.f : text_w(count, g_f.value) + 4.f;
        const float avail = hc_w - bw - 26.f - cnt_w - 20.f, sep = 26.f;
        auto total = [&] { float t = 0.f; for (size_t i = 0; i < cr.size(); ++i) t += text_w(cr[i].t, g_f.value) + (i ? sep : 0.f); return t; };
        while (cr.size() > 1 && total() > avail) cr.pop_back();   // never cut: a crumb that does not fit is left out (the big title says it anyway)
        float x = hc_x0 + bw + 26.f;
        for (size_t i = 0; i < cr.size(); ++i) {
            if (i) { chevron(hc_rtl ? hc_x0 + hc_w - (x - hc_x0) - sep / 2 : x + sep / 2, y + h / 2, hc_rtl, kTextDim, 0.55f); x += sep; }
            const float tw = text_w(cr[i].t, g_f.value);
            const D2D1_RECT_F r = hrc(x, y, x + tw + 4.f, y + h);
            const bool link = !cr[i].url.empty();
            bool hot = false;
            if (link) {
                const int xi = (int)a.help_x.size();
                a.help_x.push_back({r, cr[i].url});
                hhit(r, A_HELP_XLINK, xi);
                hot = hhot(r);
            }
            help_text_at(cr[i].t, g_f.value, x, y, tw + 4.f, h, link ? (hot ? 0xFFFFFF : kBlue) : kText);
            if (link) { const D2D1_RECT_F u = hrc(x, 0, x + tw, 0); line(u.left, y + h / 2 + 11.f, u.right, y + h / 2 + 11.f, hot ? 0xFFFFFF : kBlue, 0.8f); }
            x += tw;
        }
        if (cnt_w > 0) help_text_at(count, g_f.value, hc_x0 + hc_w - cnt_w, y, cnt_w, h, kTextSoft);
        hv_top = s_top; hv_bot = s_bot;
    }

    // The home's hero (the site's): eyebrow, a big two-tone title (the guide's heroTitle, **...** the accent), the intro, the version chip, the controller
    // chip (a button), and a few paint streaks of the Manager's blues and yellow behind
    float help_hero(float y) {
        const guide::Doc& d = a.help;
        const float hw = std::min(hc_w, std::max(380.f, std::floor(hc_w * 0.64f)));
        std::wstring ttl;
        std::vector<std::pair<UINT32, UINT32>> acc;
        {
            const std::string src = d.word("heroTitle");
            bool in = false;
            std::string seg;
            auto flush = [&] {
                const std::wstring w = upper(W8(seg));
                if (in && !w.empty()) acc.push_back({(UINT32)ttl.size(), (UINT32)w.size()});
                ttl += w;
                seg.clear();
            };
            for (size_t i = 0; i < src.size();) {
                if (src.compare(i, 2, "**") == 0) { flush(); in = !in; i += 2; }
                else seg += src[i++];
            }
            flush();
        }
        const std::wstring eb = upper(W8(d.word("eyebrow")));
        const float title_h = text_h(ttl, g_f.hero, hw);
        const std::string intro = d.word("heroText");
        const float intro_h = rich(intro, g_f.dlg, hc_x0, 0.f, std::min(hw, 760.f), kText, false, true);
        // the chips (they wrap in the hero's width)
        struct Chip { std::wstring t; size_t bold = 0; std::string url; };
        std::vector<Chip> chips;
        { const std::wstring v = W8(d.version); chips.push_back({W8(d.word("versionLabel")) + L" " + v, v.size(), std::string()}); }
        chips.push_back({W8(d.word("langCount")), 0, std::string()});
        chips.push_back({W8(d.word("controller")) + L": " + (a.help_ps ? L"PlayStation" : L"Xbox"), 0, "@pad"});
        const float chip_h = 36.f;
        std::vector<D2D1_RECT_F> cr;   // content coordinates relative to the chips' first row
        float cx = 0.f, cy = 0.f;
        for (const Chip& c : chips) {
            const float w = text_w(c.t, g_f.cat) + 30.f;
            if (cx > 0 && cx + w > hw) { cx = 0; cy += chip_h + 8.f; }
            cr.push_back(D2D1::RectF(cx, cy, cx + w, cy + chip_h));
            cx += w + 8.f;
        }
        const float chips_h = cy + chip_h;
        const std::wstring ph = help_text(d.word("padHint"));
        const float ph_h = text_h(ph, g_f.sub_wrap, hw);
        const float top_pad = 22.f;
        const float H = top_pad + 28.f + title_h + 10.f + intro_h + 18.f + chips_h + 8.f + ph_h + 26.f;
        if (hvis(y, y + H)) {
            // the streaks, behind (clipped to the hero)
            const D2D1_RECT_F hr = hrc(hc_x0, y, hc_x0 + hc_w, y + H);
            rt->PushAxisAlignedClip(hr, D2D1_ANTIALIAS_MODE_ALIASED);
            const float rx = hc_x0 + hc_w;
            struct Streak { float x0, x1, shear; uint32_t c; float al; };
            const Streak sk[] = { {0.50f, 0.62f, 0.20f, kBar, 0.34f}, {0.58f, 0.70f, 0.20f, kBlue, 0.22f}, {0.68f, 0.80f, 0.22f, 0x7B5CF0, 0.26f},
                                  {0.78f, 0.86f, 0.20f, kYellow, 0.30f}, {0.84f, 0.96f, 0.24f, 0xE0408A, 0.22f} };
            for (const Streak& s : sk) {
                const float a0 = rx - hc_w * (1.f - s.x0), a1 = rx - hc_w * (1.f - s.x1), sh = hc_w * s.shear;
                auto X = [&](float v) { return hc_rtl ? hc_x0 + hc_w - (v - hc_x0) : v; };
                ID2D1PathGeometry* g = poly({D2D1::Point2F(X(a0 + sh), y), D2D1::Point2F(X(a1 + sh), y), D2D1::Point2F(X(a1 - sh * 0.5f), y + H), D2D1::Point2F(X(a0 - sh * 0.5f), y + H)});
                rt->FillGeometry(g, B(s.c, s.al));
                release(g);
            }
            rt->PopAxisAlignedClip();
            float ty = y + top_pad;
            help_text_at(eb, g_f.band, hc_x0, ty, hw, 26.f, kYellow);
            ty += 28.f;
            {   // the title: white, the accent part in the Manager's blue
                const D2D1_RECT_F tr = hrc(hc_x0, ty, hc_x0 + hw, ty + title_h);
                if (IDWriteTextLayout* lay = layout(ttl, g_f.hero, tr.right - tr.left, title_h + 4.f)) {
                    if (hc_rtl) lay->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
                    ID2D1SolidColorBrush* ab = nullptr;
                    rt->CreateSolidColorBrush(rgb(kBlue), &ab);
                    for (auto& r : acc) lay->SetDrawingEffect(ab, DWRITE_TEXT_RANGE{r.first, r.second});
                    rt->DrawTextLayout(D2D1::Point2F(tr.left, tr.top), lay, B(0xFFFFFF), D2D1_DRAW_TEXT_OPTIONS_CLIP);
                    release(ab);
                    lay->Release();
                }
            }
            ty += title_h + 10.f;
            rich(intro, g_f.dlg, hc_x0, ty, std::min(hw, 760.f), kText, false);
            ty += intro_h + 18.f;
            for (size_t i = 0; i < chips.size(); ++i) {
                const D2D1_RECT_F q = hrc(hc_x0 + cr[i].left, ty + cr[i].top, hc_x0 + cr[i].right, ty + cr[i].bottom);
                const bool btn = !chips[i].url.empty();
                int idx = -1;
                if (btn) idx = help_reg(q, chips[i].url, false);
                const bool foc = btn && idx == a.help_focus, hot = btn && !foc && hhot(q);
                if (btn) row_shell(q, foc, hot, 6.f);
                else {
                    fill(q, 0x0F1426, 0.85f);
                    rt->DrawRectangle(D2D1::RectF(q.left + 0.5f, q.top + 0.5f, q.right - 0.5f, q.bottom - 0.5f), B(kRowEdge, 0.9f), 1.f);
                }
                if (IDWriteTextLayout* lay = layout(chips[i].t, g_f.cat, q.right - q.left - 16.f, chip_h)) {
                    lay->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                    if (chips[i].bold) lay->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, DWRITE_TEXT_RANGE{(UINT32)(chips[i].t.size() - chips[i].bold), (UINT32)chips[i].bold});
                    rt->DrawTextLayout(D2D1::Point2F(q.left + 8.f, q.top), lay, B(foc ? kDark : (btn ? kText : kTextSoft)), D2D1_DRAW_TEXT_OPTIONS_CLIP);
                    lay->Release();
                }
                if (btn) hhit(q, A_HELP_LINK, idx);
            }
            ty += chips_h + 8.f;
            help_text_at(ph, g_f.sub_wrap, hc_x0, ty, hw, ph_h + 4.f, kTextDim);
        } else {   // off screen: the targets are still registered (the keys move between them)
            const float ty = y + top_pad + 28.f + title_h + 10.f + intro_h + 18.f;
            for (size_t i = 0; i < chips.size(); ++i)
                if (!chips[i].url.empty()) help_reg(hrc(hc_x0 + cr[i].left, ty + cr[i].top, hc_x0 + cr[i].right, ty + cr[i].bottom), chips[i].url, false);
        }
        return y + H;
    }

    // The Support buttons (one per link of kSupportLinks): the Help home's block and the support page use this one drawing. Returns their height.
    float help_support_buttons(float x, float y, float bh, float centre_w = 0.f) {
        float bx = x;
        if (centre_w > 0.f) {   // centred in a width: the row's own width first
            float tot = -10.f;
            for (int n = 0; const SupportLink* l = support_link(n); ++n) tot += text_w(l->name, g_f.button) + 48.f + (bh > 44.f ? 40.f : 0.f) + 10.f;
            bx = x + std::max(0.f, (centre_w - tot) / 2);
        }
        const bool vis = hvis(y, y + bh);
        for (int n = 0; support_link(n); ++n) {
            const SupportLink* l = support_link(n);
            const float bw = text_w(l->name, g_f.button) + 48.f + (bh > 44.f ? 40.f : 0.f);
            const D2D1_RECT_F b = hrc(bx, y, bx + bw, y + bh);
            const int idx = help_reg(b, to_utf8(l->url), false);
            if (vis) {
                const bool foc = idx == a.help_focus, hot = !foc && hhot(b);
                row_shell(b, foc, hot, 6.f);
                text_mid(l->name, g_f.button, b, foc ? kDark : kText);
                hhit(b, A_HELP_LINK, idx);
            }
            bx += bw + 10.f;
        }
        return bh;
    }

    // The Support block (the site's home has it too): the support page's own sentence, then a button per link of the one table (kSupportLinks)
    float help_support(float y) {
        auto sp = a.help.page_by_id.find("support-project");
        if (sp == a.help.page_by_id.end() || !support_link(0)) return y;
        const guide::Page& p = a.help.pages[sp->second];
        const float pad = 18.f, tx = hc_x0 + pad + 6.f, tw = hc_w - 2 * pad - 6.f;
        const float th = rich(p.what, g_f.dlg, tx, 0.f, tw, kText, true, true), bh = 40.f;
        const float H = pad + th + 14.f + bh + pad;
        const D2D1_RECT_F r = hrc(hc_x0, y, hc_x0 + hc_w, y + H);
        const bool vis = hvis(y, y + H);
        if (vis) {
            fill(r, 0x121830, 0.9f);
            rt->DrawRectangle(D2D1::RectF(r.left + 0.5f, r.top + 0.5f, r.right - 0.5f, r.bottom - 0.5f), B(kRowEdge, 0.8f), 1.f);
            fill(hc_rtl ? D2D1::RectF(r.right - 5.f, r.top, r.right, r.bottom) : D2D1::RectF(r.left, r.top, r.left + 5.f, r.bottom), kBlue);
            rich(p.what, g_f.dlg, tx, y + pad, tw, kText);
        }
        help_support_buttons(hc_x0 + pad + 6.f, y + pad + th + 14.f, bh);
        return y + H + 24.f;
    }

    // The Support me tab: its own page, in the Help home's look (streaks, hero title with the accent, the line, big buttons), centred and filled
    void support_view() {
        a.help_t.clear();
        a.help_x.clear();
        hc_w = std::min(a.W - 72.f, a.W >= 1500.f ? 1240.f : 980.f);
        hc_x0 = std::floor((a.W - hc_w) / 2);
        hc_rtl = language_rtl();
        const float top = 52.f, bottom = a.H - 100.f, vh = bottom - top;
        hv_top = top;
        hv_bot = bottom;
        const std::wstring ttl = upper(T(T_SUPPORT_ME)), line = T(T_O_SUPPORT);
        const float tw = std::min(hc_w - 40.f, 820.f), title_h = text_h(ttl, g_f.hero, tw), line_h = text_h(line, g_f.dlg, tw);
        const float bh = vh >= 760.f ? 92.f : vh >= 520.f ? 72.f : 60.f;
        const float H0 = 34.f + title_h + 22.f + line_h + 40.f + bh + 34.f, H = std::max(H0, std::floor(vh * 0.62f)), pad = std::floor((H - H0) / 2);
        const float y = top + std::max(0.f, std::floor((vh - H) / 2)) - 10.f;
        // the streaks across the panel, behind (clipped to it)
        const D2D1_RECT_F pr = D2D1::RectF(hc_x0, y, hc_x0 + hc_w, y + H);
        fill(pr, 0x101630, 0.8f);
        rt->PushAxisAlignedClip(pr, D2D1_ANTIALIAS_MODE_ALIASED);
        struct Streak { float x0, x1, shear; uint32_t c; float al; };
        const Streak sk[] = { {0.06f, 0.16f, 0.20f, kBar, 0.26f}, {0.13f, 0.22f, 0.20f, kBlue, 0.18f}, {0.70f, 0.80f, 0.20f, 0x7B5CF0, 0.22f},
                              {0.78f, 0.86f, 0.20f, kYellow, 0.24f}, {0.84f, 0.96f, 0.24f, 0xE0408A, 0.20f} };
        for (const Streak& s : sk) {
            const float a0 = hc_x0 + hc_w * s.x0, a1 = hc_x0 + hc_w * s.x1, sh = hc_w * s.shear * 0.5f;
            ID2D1PathGeometry* g = poly({D2D1::Point2F(a0 + sh, y), D2D1::Point2F(a1 + sh, y), D2D1::Point2F(a1 - sh, y + H), D2D1::Point2F(a0 - sh, y + H)});
            rt->FillGeometry(g, B(s.c, s.al));
            release(g);
        }
        rt->PopAxisAlignedClip();
        rt->DrawRectangle(D2D1::RectF(pr.left + 0.5f, pr.top + 0.5f, pr.right - 0.5f, pr.bottom - 0.5f), B(kRowEdge, 0.8f), 1.f);
        fill(D2D1::RectF(pr.left, pr.top, pr.right, pr.top + 4.f), kBlue);
        const float cx = hc_x0 + (hc_w - tw) / 2;
        float ty = y + pad + 34.f;
        if (IDWriteTextLayout* lay = layout(ttl, g_f.hero, tw, title_h + 4.f)) {   // the title, centred, in the Manager's blue like the Help's accent
            lay->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            rt->DrawTextLayout(D2D1::Point2F(cx, ty), lay, B(kBlue), D2D1_DRAW_TEXT_OPTIONS_CLIP);
            lay->Release();
        }
        ty += title_h + 22.f;
        text_mid(line, g_f.dlg, D2D1::RectF(cx, ty, cx + tw, ty + line_h + 2.f), kText);
        ty += line_h + 40.f;
        help_support_buttons(hc_x0, ty, bh, hc_w);
    }

    // Support me's key hints: exactly the keys the page answers to
    void support_footer() {
        const float cy = a.H - 42.f;
        float x = 38.f;
        if (a.help_focus >= 0 && a.help_focus < (int)a.help_t.size()) x = hint(x, cy, L"F", T(T_V_OPEN_LINK), A_HELP_ACT);
        x = hint(x, cy, L"\u2190 \u2192", T(T_H_MOVE), A_NONE);
        esc_hint(x, cy);
    }

    // Level 0: the hero, the Support block, the chapter cards
    float help_chapters(float y) {
        y = help_hero(y);
        y = help_support(y);
        std::vector<HCard> cs;
        for (int i = 0; i < (int)a.help.chapters.size(); ++i) {
            const guide::Chapter& c = a.help.chapters[i];
            HCard k;
            k.url = "#" + c.id;
            for (int pi : c.pages) {   // the first picture of the chapter: the first page that has one
                const guide::Page& pg = a.help.pages[pi];
                guide::PictureInfo pi_;
                if (!pg.img.empty() && guide::picture_info(pg.img[0].id, pi_)) { k.pic = pg.img[0].id; break; }
            }
            k.num = help_num(i + 1);
            k.title = help_text(c.title);
            k.text = help_text(c.short_text);
            k.tag = W8(help_fmt("pageCount", (int)c.pages.size()));
            k.chap = true;
            cs.push_back(std::move(k));
        }
        return help_cards(y, cs, 340.f);
    }

    // Previous / Back / Next: three buttons side by side (their slots stay when one is missing), stacked when narrow
    struct HBtn { std::wstring cap, title; std::string url; int slot; bool left; bool arrow; };
    float help_nav(float y, const std::vector<HBtn>& bt) {
        const float W = hc_w, L = hc_x0;
        const bool row = W >= 700.f;
        const float bw = row ? std::floor((W - 24.f) / 3) : W;
        std::vector<float> hs;
        float rowh = 0.f;
        for (const HBtn& b : bt) {
            const float tw = bw - 28.f - 24.f, th = text_h(b.title, g_f.sub_wrap, tw);
            hs.push_back(14.f + (b.cap.empty() ? 0.f : 20.f) + th + 14.f);
            rowh = std::max(rowh, hs.back());
        }
        for (size_t i = 0; i < bt.size(); ++i) {
            const HBtn& b = bt[i];
            const float px = row ? L + b.slot * (bw + 12.f) : L, h = row ? rowh : hs[i];
            const float tw = bw - 28.f - 24.f, th = text_h(b.title, g_f.sub_wrap, tw);
            const D2D1_RECT_F r = hrc(px, y, px + bw, y + h);
            const int idx = help_reg(r, b.url, false);
            if (hvis(y, y + h)) {
                const bool foc = idx == a.help_focus;
                row_shell(r, foc, !foc && hhot(r));
                const float tx = px + 14.f + (b.arrow && b.left ? 18.f : 0.f);
                float ty = y + 14.f;
                if (!b.cap.empty()) { help_text_at(upper(b.cap), g_f.caption, tx, ty, tw, 20.f, foc ? kBlueDeep : kBlue); ty += 20.f; }
                help_text_at(b.title, g_f.sub_wrap, tx, ty, tw, th + 4.f, foc ? kDark : kText);
                if (b.arrow) chevron(b.left != hc_rtl ? r.left + 18.f : r.right - 18.f, r.top + h / 2, b.left, foc ? kDark : kTextSoft, 0.8f);
                hhit(r, A_HELP_LINK, idx);
            }
            if (!row) y += h + 8.f;
        }
        if (row) y += rowh + 8.f;
        return y;
    }

    // Level 1: the chapter's big number, its title and lead, the cards of its pages, then the other chapters
    float help_pages(float y, const guide::Chapter& c) {
        const float numw = 104.f, tw = hc_w - numw - 8.f;
        const std::wstring title = help_text(c.title), lead = help_text(c.short_text);
        const float th = text_h(title, g_f.h1, tw), lh = lead.empty() ? 0.f : text_h(lead, g_f.dlg, tw);
        const float hh = std::max(64.f, th + (lh > 0 ? 6.f + lh : 0.f));
        if (hvis(y, y + hh)) {
            help_text_at(help_num(a.help_ch + 1), g_f.num, hc_x0, y, numw, 60.f, kBlue);
            help_text_at(title, g_f.h1, hc_x0 + numw, y, tw, th + 4.f, 0xFFFFFF);
            if (lh > 0) help_text_at(lead, g_f.dlg, hc_x0 + numw, y + th + 6.f, tw, lh + 4.f, kTextSoft);
        }
        y += hh + 10.f;
        if (hvis(y, y + 2.f)) { const D2D1_RECT_F u = hrc(hc_x0, 0, hc_x0 + hc_w, 0); rule(u.left, y, u.right); }
        y += 18.f;
        if (!c.lang.empty() && c.lang != a.help.code) {
            const std::wstring n = help_text(a.help.word("notTranslated"));
            const float nh = text_h(n, g_f.value_wrap, hc_w - 4.f);
            if (hvis(y, y + nh)) help_text_at(n, g_f.value_wrap, hc_x0, y, hc_w - 4.f, nh + 4.f, kYellow);
            y += nh + 12.f;
        }
        std::vector<HCard> cs;
        for (int pi : c.pages) {
            const guide::Page& p = a.help.pages[pi];
            HCard k;
            k.url = "#" + p.id;
            { guide::PictureInfo pi_; if (!p.img.empty() && guide::picture_info(p.img[0].id, pi_)) k.pic = p.img[0].id; }
            k.num = help_num(p.n);
            k.title = help_text(p.title);
            k.text = help_text(p.what);
            cs.push_back(std::move(k));
        }
        y = help_cards(y, cs, 330.f);
        std::vector<HBtn> bt;
        if (a.help_ch > 0) { const guide::Chapter& q = a.help.chapters[a.help_ch - 1]; bt.push_back({W8(a.help.word("prev")), help_text(q.title), "#" + q.id, 0, true, true}); }
        bt.push_back({std::wstring(), W8(a.help.word("allChapters")), "#top", 1, false, false});
        if (a.help_ch + 1 < (int)a.help.chapters.size()) { const guide::Chapter& q = a.help.chapters[a.help_ch + 1]; bt.push_back({W8(a.help.word("next")), help_text(q.title), "#" + q.id, 2, false, true}); }
        return help_nav(y + 4.f, bt) + 8.f;
    }

    // A heading of a block of a page: blue capitals and a thin line under them (the site's)
    float help_label(float l, float y, float w, const std::string& s) {
        if (hvis(y, y + 32.f)) {
            const D2D1_RECT_F b = hrc(l, y, l + w, y + 26.f);
            help_text_at(upper(W8(s)), g_f.band, l, y, w, 26.f, kBlue);
            line(b.left, y + 28.f, b.right, y + 28.f, kRowEdge, 0.7f);
        }
        return 38.f;
    }

    // Level 2: a page: the title and what it is; at the left the picture(s) (a click or Enter opens them full size), at the right Where / What to do /
    // On this screen / Good to know; under them See also and Previous / Back / Next. One column when the window is narrow.
    float help_page_body(float y) {
        const guide::Doc& d = a.help;
        const guide::Page& p = d.pages[a.help_page];
        const guide::Chapter& ch = d.chapters[p.chapter];
        const float L = hc_x0, W = hc_w;
        if (!ch.lang.empty() && ch.lang != d.code) {
            const std::wstring n = help_text(d.word("notTranslated"));
            const float nh = text_h(n, g_f.value_wrap, W - 4.f);
            if (hvis(y, y + nh)) help_text_at(n, g_f.value_wrap, L, y, W - 4.f, nh + 4.f, kYellow);
            y += nh + 8.f;
        }
        y += rich(p.title, g_f.h1, L, y, W, 0xFFFFFF, false) + 10.f;
        y += rich(p.what, g_f.dlg, L, y, std::min(W, 860.f), 0xE6E6E6) + 22.f;
        if (p.id == "support-project" && support_link(0)) y += help_support_buttons(L, y, 56.f) + 26.f;   // the page's point: the same buttons as the home's block
        const bool two = W >= 860.f && !p.img.empty();
        const float gap = 30.f, mw = two ? std::min(660.f, std::floor((W - gap) * 0.54f)) : std::min(660.f, W);
        const float ix = two ? L + mw + gap : L, iw = two ? W - mw - gap : std::min(W, 900.f);
        float ly = y, ry = y;
        // the pictures (the aspect ratio kept), each with the bar that opens it full size
        for (int k = 0; k < (int)p.img.size(); ++k) {
            App::HelpPic& hp = help_pic(p.img[k].id);
            if (hp.w <= 0) continue;
            const float ph = std::floor(mw * hp.h / hp.w), barh = 36.f;
            const D2D1_RECT_F pr = hrc(L, ly, L + mw, ly + ph), all = hrc(L, ly, L + mw, ly + ph + barh);
            const int idx = help_reg(all, "@zoom:" + std::to_string(k), false);
            if (hvis(ly, ly + ph + barh)) {
                const bool foc = idx == a.help_focus, hot = !foc && hhot(all);
                if (hp.bmp) rt->DrawBitmap(hp.bmp, pr, 1.f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
                else help_placeholder(pr, hc_rtl ? marked(help_plain(p.img[k].alt)) : help_plain(p.img[k].alt), hp.state, hc_rtl);
                const D2D1_RECT_F br = hrc(L, ly + ph, L + mw, ly + ph + barh);
                if (foc) row_shell(D2D1::RectF(br.left, br.top, br.right, br.bottom), true, false, 1.f);
                else fill(br, 0x141832, 0.95f);
                const uint32_t ic = foc ? kDark : hot ? 0xFFFFFF : kText;
                const float ex = hc_rtl ? br.right - 22.f : br.left + 22.f, ey = ly + ph + barh / 2;   // the "open full size" sign: a diagonal with two corners
                line(ex - 5.f, ey + 5.f, ex + 5.f, ey - 5.f, ic, 1.f, 1.6f);
                line(ex + 0.f, ey - 5.f, ex + 5.f, ey - 5.f, ic, 1.f, 1.6f); line(ex + 5.f, ey - 5.f, ex + 5.f, ey, ic, 1.f, 1.6f);
                line(ex - 5.f, ey + 0.f, ex - 5.f, ey + 5.f, ic, 1.f, 1.6f); line(ex - 5.f, ey + 5.f, ex, ey + 5.f, ic, 1.f, 1.6f);
                help_text_at(W8(d.word("openPicture")), g_f.cat, L + 44.f, ly + ph, mw - 56.f, barh, ic);
                rt->DrawRectangle(D2D1::RectF(pr.left - 0.5f, pr.top - 0.5f, pr.right + 0.5f, br.bottom + 0.5f), B(foc || hot ? kBlue : kRowEdge, foc || hot ? 1.f : 0.8f), foc || hot ? 2.f : 1.f);
                hhit(all, A_HELP_LINK, idx);
            }
            ly += ph + barh + 20.f;
        }
        if (!two) ry = ly;
        // Where: the path of the screens, each one a box, the last one the selected look
        if (!p.path.empty()) {
            ry += help_label(ix, ry, iw, d.word("where"));
            float cx = 0.f, rowh = 0.f;
            for (size_t i = 0; i < p.path.size(); ++i) {
                const std::wstring hop = help_text(p.path[i]);
                const float bw = std::min(iw - 8.f, text_w(hop, g_f.value) + 26.f), th = text_h(hop, g_f.value_wrap, bw - 24.f), bh = th + 10.f;
                if (cx > 0 && cx + bw > iw) { ry += rowh + 8.f; cx = 0; rowh = 0; }
                const D2D1_RECT_F r = hrc(ix + cx, ry, ix + cx + bw, ry + bh);
                const bool last = i + 1 == p.path.size();
                if (hvis(ry, ry + bh)) {
                    row_shell(r, last, false, 5.f, !last);
                    help_text_at(hop, g_f.value_wrap, ix + cx + 12.f, ry + 5.f, bw - 24.f, th + 4.f, last ? kDark : kText);
                }
                cx += bw;
                rowh = std::max(rowh, bh);
                if (!last) {
                    if (cx + 24.f > iw) { ry += rowh + 8.f; cx = 0; rowh = 0; }
                    else {
                        if (hvis(ry, ry + bh)) {
                            const D2D1_RECT_F s = hrc(ix + cx, ry, ix + cx + 24.f, ry + bh);
                            chevron((s.left + s.right) / 2, ry + bh / 2, hc_rtl, kBlue, 0.6f);
                        }
                        cx += 24.f;
                    }
                }
            }
            ry += rowh + 22.f;
        }
        if (!p.steps.empty()) {   // What to do: numbered steps
            ry += help_label(ix, ry, iw, d.word("steps"));
            for (size_t i = 0; i < p.steps.size(); ++i) {
                const float h = std::max(28.f, rich(p.steps[i], g_f.value_wrap, ix + 40.f, ry, iw - 40.f, kText, true, true));
                if (hvis(ry, ry + h)) {
                    const D2D1_RECT_F b = hrc(ix, ry, ix + 28.f, ry + 28.f);
                    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F((b.left + b.right) / 2, (b.top + b.bottom) / 2), 14.f, 14.f), B(kBar));
                    text(std::to_wstring(i + 1), g_f.drop_kinds, b.left, b.top, 28.f, 28.f, 0xFFFFFF);
                }
                rich(p.steps[i], g_f.value_wrap, ix + 40.f, ry + 2.f, iw - 40.f, kText);
                ry += h + 12.f;
            }
            ry += 8.f;
        }
        if (!p.rows.empty()) {    // On this screen: the rows, a term and what it does
            ry += help_label(ix, ry, iw, d.word("rows"));
            const bool side = iw >= 440.f;
            const float tw = side ? std::floor(iw * 0.36f) : iw, dw = side ? iw - tw - 14.f : iw;
            for (const auto& row : p.rows) {
                const float h1 = rich(row.first, g_f.value_wrap, ix, ry, tw, 0xFFFFFF, true, true, true);
                const float h2 = rich(row.second, g_f.value_wrap, side ? ix + tw + 14.f : ix, side ? ry : ry + h1 + 2.f, dw, kText, true, true);
                const float h = side ? std::max(h1, h2) : h1 + 2.f + h2;
                if (hvis(ry, ry + h)) {
                    const D2D1_RECT_F ln = hrc(ix, 0, ix + iw, 0);
                    line(ln.left, ry + h + 6.f, ln.right, ry + h + 6.f, 0xFFFFFF, 0.14f);
                }
                rich(row.first, g_f.value_wrap, ix, ry, tw, 0xFFFFFF, true, false, true);
                rich(row.second, g_f.value_wrap, side ? ix + tw + 14.f : ix, side ? ry : ry + h1 + 2.f, dw, kText);
                ry += h + 13.f;
            }
            ry += 8.f;
        }
        if (!p.tip.empty()) {     // Good to know
            const float th = rich(p.tip, g_f.value_wrap, ix + 20.f, ry, iw - 36.f, kText, true, true);
            const float bh = 12.f + 24.f + th + 14.f;
            const D2D1_RECT_F r = hrc(ix, ry, ix + iw, ry + bh);
            if (hvis(ry, ry + bh)) {
                fill(r, 0x1B1E2A, 0.95f);
                rt->DrawRectangle(D2D1::RectF(r.left + 0.5f, r.top + 0.5f, r.right - 0.5f, r.bottom - 0.5f), B(kRowEdge, 0.75f), 1.f);
                fill(hc_rtl ? D2D1::RectF(r.right - 5.f, r.top, r.right, r.bottom) : D2D1::RectF(r.left, r.top, r.left + 5.f, r.bottom), kBar);
                help_text_at(upper(W8(d.word("info"))), g_f.label, ix + 20.f, ry + 10.f, iw - 36.f, 24.f, kBlue);
            }
            rich(p.tip, g_f.value_wrap, ix + 20.f, ry + 36.f, iw - 36.f, kText);
            ry += bh + 14.f;
        }
        y = std::max(ly, ry) + 10.f;
        // See also: the pages it points to
        std::vector<int> see;
        for (const std::string& id : p.see) if (auto it = d.page_by_id.find(id); it != d.page_by_id.end()) see.push_back(it->second);
        if (!see.empty()) {
            y += help_label(L, y, W, d.word("seeAlso"));
            for (int fi : see) {
                const guide::Page& q = d.pages[fi];
                const std::wstring title = help_text(q.title), cap = help_text(d.chapters[q.chapter].title);
                const float tw = W - 30.f - 40.f, th = text_h(title, g_f.dlg, tw), h = std::max(48.f, 10.f + th + 20.f + 10.f);
                const D2D1_RECT_F r = hrc(L, y, L + W, y + h);
                const int idx = help_reg(r, "#" + q.id, false);
                if (hvis(y, y + h)) {
                    const bool foc = idx == a.help_focus;
                    row_shell(r, foc, !foc && hhot(r));
                    help_text_at(title, g_f.dlg, L + 14.f, y + 10.f, tw, th + 4.f, foc ? kDark : kText);
                    help_text_at(cap, g_f.cat, L + 14.f, y + 10.f + th + 2.f, tw, 20.f, foc ? kBlueDeep : kTextDim);
                    chevron(hc_rtl ? r.left + 22.f : r.right - 22.f, r.top + h / 2, hc_rtl, foc ? kDark : kTextSoft, 0.8f);
                    hhit(r, A_HELP_LINK, idx);
                }
                y += h + 8.f;
            }
            y += 10.f;
        }
        std::string back = d.word("backTo");
        if (const size_t at = back.find("%s"); at != std::string::npos) back.replace(at, 2, ch.title);
        std::vector<HBtn> bt;
        if (a.help_page > 0) { const guide::Page& q = d.pages[a.help_page - 1]; bt.push_back({W8(d.word("prev")), help_text(q.title), "#" + q.id, 0, true, true}); }
        bt.push_back({std::wstring(), help_text(back), "#" + ch.id, 1, false, false});
        if (a.help_page + 1 < (int)d.pages.size()) { const guide::Page& q = d.pages[a.help_page + 1]; bt.push_back({W8(d.word("next")), help_text(q.title), "#" + q.id, 2, false, true}); }
        return help_nav(y, bt) + 8.f;
    }

    void help_view() {
        help_sync(a);
        a.help_t.clear();
        a.help_x.clear();
        if (a.help.pages.empty()) return;
        const bool page = a.help_level == 2;
        const guide::Chapter& chap = a.help.chapters[std::min(a.help_ch, (int)a.help.chapters.size() - 1)];
        const guide::Chapter& pch = page ? a.help.chapters[a.help.pages[a.help_page].chapter] : chap;
        hc_w = std::min(a.W - 72.f, page ? 1180.f : 1500.f);
        hc_x0 = std::floor((a.W - hc_w) / 2);
        hc_rtl = language_rtl() && (a.help_level < 2 || pch.lang.empty() || pch.lang == a.help.code);
        const float bottom = a.H - 100.f;
        float top = 52.f;
        hv_top = top;
        hv_bot = bottom;
        if (a.help_level > 0) {   // the fixed row: Back, where we are, how many pages
            const std::wstring cnt = page ? W8(help_fmt("pageOf", a.help.pages[a.help_page].n, (int)pch.pages.size())) : W8(help_fmt("pageCount", (int)chap.pages.size()));
            help_crumbs(56.f, cnt);
            top = 100.f;
            hv_top = top;
        }
        a.help_view = bottom - top;
        a.help_scroll = std::max(0.f, std::min(a.help_scroll, std::max(0.f, a.help_h - a.help_view)));
        const bool scrolls = a.help_h > a.help_view + 1.f;
        Fade pf = push_fade(D2D1::RectF(0.f, top, a.W, bottom), 0.f, 0.f, scrolls ? 28.f : 0.f);
        const float y = top - a.help_scroll + (a.help_level == 0 ? 0.f : 8.f);
        float end = y;
        if (a.help_level == 0) end = help_chapters(y);
        else if (a.help_level == 1) end = help_pages(y, chap);
        else end = help_page_body(y);
        pop_fade(pf);
        a.help_want.clear();   // laid out once: a target that was not there is not waited for
        const float h_before = a.help_h;
        a.help_h = end + a.help_scroll - top + 12.f;
        if (std::fabs(a.help_h - h_before) > 1.f) a.animating = true;   // laid out with the height of before: once more
        if (a.help_h > a.help_view + 1.f) {   // the game's thin scroll bar
            const float bx = a.W - 22.f;
            fill(D2D1::RectF(bx, top, bx + 3.f, bottom), 0xFFFFFF, 0.08f);
            const float th = std::max(30.f, a.help_view * a.help_view / a.help_h);
            const float ty = top + (a.help_view - th) * (a.help_scroll / (a.help_h - a.help_view));
            fill(D2D1::RectF(bx, ty, bx + 3.f, ty + th), 0x1E6FD9);
        }
        // the card / link / button the keys moved to is brought into view
        if (a.help_reveal) {
            a.help_reveal = false;
            if (a.help_focus >= 0 && a.help_focus < (int)a.help_t.size()) {
                const App::HelpTarget& t = a.help_t[a.help_focus];
                float s = a.help_scroll;
                if (t.url == "@back") s = 0.f;
                else if (t.r.top < top + 8.f) s -= top + 8.f - t.r.top;
                else if (t.r.bottom > bottom - 12.f) s += t.r.bottom - (bottom - 12.f);
                s = std::max(0.f, std::min(s, std::max(0.f, a.help_h - a.help_view)));
                if (std::fabs(s - a.help_scroll) > 0.5f) { a.help_scroll = s; a.animating = true; }
            }
        }
        if (a.help_zoom >= 0) help_zoom_view();
    }

    // A picture of the page at the size of the window (the aspect ratio kept), over everything but the header and the footer; a visible Close
    void help_zoom_view() {
        const guide::Page& p = a.help.pages[std::min(a.help_page, (int)a.help.pages.size() - 1)];
        if (a.help_zoom >= (int)p.img.size()) { a.help_zoom = -1; return; }
        const float t = 52.f, b = a.H - 92.f;
        fill(D2D1::RectF(0.f, t, a.W, b), 0x05070E, 1.f);
        a.hits.push_back({D2D1::RectF(0.f, t, a.W, b), A_HELP_ZCLOSE, 0});
        const guide::Picture& pc = p.img[a.help_zoom];
        App::HelpPic& hp = help_pic(pc.id);
        const std::wstring alt = marked(help_plain(pc.alt));
        const float aw = a.W - 140.f, ah_alt = alt.empty() ? 0.f : text_h(alt, g_f.value_wrap, aw);
        const float avail_h = (b - t) - 24.f - ah_alt - (alt.empty() ? 0.f : 12.f) - 30.f - 36.f;
        const float ptop = t + 54.f;
        if (hp.w > 0) {
            const float k = std::min(2.f, std::min(aw / hp.w, avail_h / hp.h));
            const float pw = std::floor(hp.w * k), ph = std::floor(hp.h * k);
            const float px = std::floor((a.W - pw) / 2), py = ptop;
            const D2D1_RECT_F pr = D2D1::RectF(px, py, px + pw, py + ph);
            if (hp.bmp) rt->DrawBitmap(hp.bmp, pr, 1.f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
            else help_placeholder(pr, marked(help_plain(pc.alt)), hp.state, false);
            rt->DrawRectangle(D2D1::RectF(px - 0.5f, py - 0.5f, px + pw + 0.5f, py + ph + 0.5f), B(kRowEdge), 1.f);
            if (!alt.empty() && hp.bmp) text(alt, g_f.value_wrap, 70.f, py + ph + 12.f, aw, ah_alt + 4.f, kTextSoft);
        } else {   // a picture the pack does not know: its frame and its description, not an empty screen
            const float pw = std::min(aw, avail_h * 16.f / 9.f), ph = std::floor(pw * 9.f / 16.f), px = std::floor((a.W - pw) / 2);
            help_placeholder(D2D1::RectF(px, ptop, px + pw, ptop + ph), alt, (int)guide::PicState::Failed, false);
        }
        {   // Close, at the top right
            const std::wstring cl = W8(a.help.word("close"));
            const float cw = text_w(cl, g_f.band) + 56.f;
            const D2D1_RECT_F r = D2D1::RectF(a.W - 36.f - cw, t + 8.f, a.W - 36.f, t + 8.f + 34.f);
            const bool hot = a.mouse.x >= 0 && hit_at(r);
            row_shell(r, hot, false, 6.f);
            const uint32_t c = hot ? kDark : kText;
            const float cx = r.left + 20.f, cy = (r.top + r.bottom) / 2;
            line(cx - 5.f, cy - 5.f, cx + 5.f, cy + 5.f, c, 1.f, 1.8f);
            line(cx - 5.f, cy + 5.f, cx + 5.f, cy - 5.f, c, 1.f, 1.8f);
            text(cl, g_f.band, r.left + 38.f, r.top, cw - 40.f, r.bottom - r.top, c);
            a.hits.push_back({r, A_HELP_ZCLOSE, 0});
        }
        const int n = (int)p.img.size();
        if (n > 1) {   // the other pictures of the page: the arrows at the sides and the count
            for (int s = 0; s < 2; ++s) {
                const D2D1_RECT_F r = s == 0 ? D2D1::RectF(16.f, t + (b - t) / 2 - 36.f, 56.f, t + (b - t) / 2 + 36.f)
                                             : D2D1::RectF(a.W - 56.f, t + (b - t) / 2 - 36.f, a.W - 16.f, t + (b - t) / 2 + 36.f);
                const bool hot = a.mouse.x >= 0 && hit_at(r);
                chevron((r.left + r.right) / 2, (r.top + r.bottom) / 2, s == 0, hot ? 0xFFFFFF : kTextSoft, 1.2f);
                a.hits.push_back({r, A_HELP_ZOOM, (a.help_zoom + (s == 0 ? n - 1 : 1)) % n});
            }
            const std::wstring c = std::to_wstring(a.help_zoom + 1) + L" / " + std::to_wstring(n);
            text(c, g_f.cat, a.W / 2 - 30.f, b - 28.f, 60.f, 22.f, kTextSoft);
        }
    }

    // The footer: exactly the keys that work in the view shown (see WM_KEYDOWN's Help branch)
    void help_footer() {
        const float cy = a.H - 42.f;
        float x = 38.f;
        const guide::Doc& d = a.help;
        if (d.pages.empty()) { esc_hint(x, cy); return; }
        const guide::Page& pg = d.pages[std::min(a.help_page, (int)d.pages.size() - 1)];
        if (a.help_zoom >= 0) {   // a picture full size: its own keys
            if (pg.img.size() > 1) x = hint(x, cy, L"\u2190 \u2192", T(T_H_MOVE), A_NONE);
            esc_hint(x, cy);
            return;
        }
        const bool focused = a.help_focus >= 0 && a.help_focus < (int)a.help_t.size();
        if (focused) x = hint(x, cy, L"F", T(T_V_OPEN_LINK), A_HELP_ACT);
        x = hint(x, cy, L"\u2190 \u2191 \u2193 \u2192", T(T_H_MOVE), A_NONE);
        if (a.help_h > a.help_view + 1.f) x = hint(x, cy, L"PgUp PgDn", T(T_H_SCROLL), A_NONE);
        if (a.help_level == 2) {
            x = hint(x, cy, L"Q", W8(d.word("prev")), A_HELP_PREV, a.help_page > 0);
            x = hint(x, cy, L"E", W8(d.word("next")), A_HELP_NEXT, a.help_page + 1 < (int)d.pages.size());
            if (!pg.img.empty()) x = hint(x, cy, L"Z", T(T_H_ZOOM), A_HELP_ZOOM);
        }
        x = hint(x, cy, L"P", W8(d.word("controller")) + L": " + (a.help_ps ? L"PlayStation" : L"Xbox"), A_HELP_PAD);
        esc_hint(x, cy);
    }

    // What a package does, for the list's panel
    TextId pkg_text(const std::string& id) {
        static const std::pair<const char*, TextId> k[] = {
            {"slots_loader", T_PKG_SLOTS_LOADER}, {"native_core", T_PKG_NATIVE_CORE}, {"training_lab", T_PKG_TRAINING_LAB},
            {"recording_manager", T_PKG_RECORDING_MANAGER}, {"profile_mod", T_PKG_PROFILE_MOD}, {"color_mod", T_PKG_COLOR_MOD},
            {"custom_combos", T_PKG_CUSTOM_COMBOS}, {kBaseId, T_PKG_REFRAMEWORK} };
        for (auto& [i, t] : k) if (id == i) return t;
        return T__COUNT;
    }

    // ---- the Home's list: a row per mod (its choice, or what it is), the INSTALL row; the selected one at the right ----
    void home_list_view() {
        const SuiteCheck& c = a.up_check;
        const float x0 = 36.f, top = 108.f, bottom = a.H - 100.f;
        const float rw = std::floor((a.W - 72.f) * 0.585f), vw = std::min(300.f, rw * 0.45f), rh = 40.f;
        panel_band(x0, x0 + rw, top, T(T_HOME_LIST_TITLE));
        const float y0 = top + 40.f;
        a.home_view = bottom - y0;
        a.list_rect = D2D1::RectF(x0 - 4.f, y0 - 2.f, x0 + rw + 4.f, bottom);
        const std::vector<HomeRow> rows = home_rows(a);
        const std::vector<std::string> chosen = home_chosen(a);
        const HomePreview hp = home_preview(a);
        Fade fd = push_fade(D2D1::RectF(x0 - 4.f, y0 - 2.f, x0 + rw + 4.f, bottom), 0.f, 0.f, a.home_h > a.home_view + 1.f ? 24.f : 0.f);
        float y = y0 - a.home_scroll;
        for (int i = 0; i < (int)rows.size(); ++i) {
            const HomeRow& r = rows[i];
            const bool sel = a.home_sel == i;
            if (r.install) {
                y += 6.f;
                const D2D1_RECT_F b = D2D1::RectF(x0, y, x0 + rw, y + 52.f);
                const bool on = hp.zips > 0 && !a.installing && a.up_busy != 2;
                row_shell(b, sel && on, !sel && on && a.mouse.x >= 0 && hit_at(b), 10.f, !on);
                const std::wstring s = on ? upper(T(T_HOME_INSTALL_N, {std::to_string(hp.zips)})) : T(T_HOME_NOTHING);
                IDWriteTextFormat* f = on ? g_f.big : g_f.line;
                if (text_w(s, f) > rw - 40.f) marquee(s, g_f.row, b.left + 20.f, b.top, rw - 40.f, 52.f, sel && on ? kDark : on ? kText : kTextDim, sel, 0);
                else text(s, f, b.left, b.top, rw, 52.f, sel && on ? kDark : on ? kText : kTextDim);
                a.hits.push_back({b, A_HOME_ROW, i});
                y += 52.f;
                continue;
            }
            const D2D1_RECT_F rr = D2D1::RectF(x0, y, x0 + rw, y + rh);
            row_shell(rr, sel, !sel && a.mouse.x >= 0 && hit_at(rr));
            a.hits.push_back({rr, A_HOME_ROW, i});
            const std::wstring name = W8(r.base ? c.base.name : c.packages[r.pkg].name);
            marquee(name, g_f.row, x0 + 18.f, y, rw - vw - 36.f, rh, sel ? kDark : kText, sel, 0);
            const RowState st = home_row_state(a, r, chosen);
            std::wstring v;
            uint32_t vc = kText;
            switch (st) {
                case RowState::On: v = T(T_HOME_V_ON); break;
                case RowState::Off: v = T(T_HOME_V_OFF); vc = kTextDim; break;
                case RowState::Required: v = T(T_HOME_V_REQUIRED); vc = kTextSoft; break;
                case RowState::Present: v = T(T_HOME_V_PRESENT); vc = kTextSoft; break;
                case RowState::Installed: v = T(T_HOME_V_INSTALLED, {c.packages[r.pkg].installed}); vc = kTextSoft; break;
                case RowState::Update: v = T(T_HOME_V_UPDATE, {c.packages[r.pkg].version}); vc = kYellow; break;
                case RowState::Manager: v = T(T_HOME_V_MANAGER); vc = kTextDim; break;
                case RowState::ByHand: v = T(T_UP_BY_HAND); vc = kTextDim; break;
            }
            const D2D1_RECT_F vr = D2D1::RectF(rr.right - 6.f - vw, y, rr.right - 6.f, y + rh);
            const bool toggles = st == RowState::On || st == RowState::Off;
            if (toggles) value_control(vr, v, sel, true, i, false, sel ? (st == RowState::On ? kDark : 0x6A6D75) : vc);
            else value_control(vr, v, sel, false, i, false, sel ? 0x4A4D55 : vc);
            y += rh + 6.f;
        }
        pop_fade(fd);
        a.home_h = y + a.home_scroll - y0;
        home_panel(rows, chosen, hp);
    }

    void home_panel(const std::vector<HomeRow>& rows, const std::vector<std::string>& chosen, const HomePreview& hp) {
        const SuiteCheck& c = a.up_check;
        const float px = 36.f + std::floor((a.W - 72.f) * 0.585f) + 48.f, pr = a.W - 36.f, top = 108.f;
        const HomeRow* r = a.home_sel >= 0 && a.home_sel < (int)rows.size() ? &rows[a.home_sel] : nullptr;
        const SuitePackage* p = r && r->pkg >= 0 ? &c.packages[r->pkg] : nullptr;
        panel_band(px, pr, top, r && r->base ? W8(c.base.name) : p ? W8(p->name) : T(T_P_DETAILS));
        float y = top + 40.f;
        const float lx = px + 22.f, vx = px + 32.f, vw = pr - vx - 4.f;
        auto label = [&](TextId id) { text(T(id), g_f.label, lx, y, pr - lx, 24.f, kBlue); y += 24.f; };
        auto value = [&](const std::wstring& s, uint32_t col = 0xE6E6E6) {
            const float h = std::max(21.f, text_h(s, g_f.value_wrap, vw));
            text(s, g_f.value_wrap, vx, y, vw, h + 4.f, col);
            y += h + 10.f;
        };
        if (!r) return;
        if (r->install) {
            value(T(c.base_present ? T_HOME_WHAT_KEEP : T_HOME_WHAT, {c.latest, std::to_string(hp.mods), home_mb(hp.bytes)}));
            return;
        }
        const std::string id = r->base ? std::string(kBaseId) : p->id;
        if (pkg_text(id) != T__COUNT) { label(T_HOME_P_WHAT); value(T(pkg_text(id))); }
        label(T_HOME_P_VERSION);
        value(W8(r->base ? c.base.version : p->version));
        label(T_HOME_P_SIZE);
        value(W8(home_mb(r->base ? c.base.size : p->size)));
        label(T_HOME_P_STATE);
        if (r->base) value(c.base_present ? T(T_HOME_V_PRESENT) : T(T_HOME_NOT_THERE));
        else value(!p->present ? T(T_HOME_NOT_THERE) : p->installed.empty() ? T(T_UP_BY_HAND) : W8(p->installed));
        if (p && !p->needs.empty()) {
            label(T_HOME_P_NEEDS);
            std::string names;
            for (auto& d : p->needs)
                for (auto& q : c.packages) if (q.id == d) names += (names.empty() ? "" : ", ") + q.name;
            value(W8(names));
        }
        (void)chosen;
    }

    // ---- the button that starts the game (through Steam), at the right of the key hints ----
    // Add mods, with files in the list: the one button that places them (bottom right)
    void install_button(float cy, int n, bool enabled) {
        const std::wstring label = T(T_H_INSTALL_ALL) + L" (" + std::to_wstring(n) + L")";
        const float lw = text_w(label, g_f.row), w = std::max(200.f, lw + 56.f), h = 46.f;
        const D2D1_RECT_F r = D2D1::RectF(a.W - 36.f - w, cy - h / 2, a.W - 36.f, cy + h / 2);
        const bool hot = enabled && a.mouse.x >= 0 && hit_at(r);
        ID2D1PathGeometry* p = poly({D2D1::Point2F(r.left, r.top), D2D1::Point2F(r.right, r.top), D2D1::Point2F(r.right, r.bottom - 10.f),
                                     D2D1::Point2F(r.right - 10.f, r.bottom), D2D1::Point2F(r.left, r.bottom)});
        rt->FillGeometry(p, B(hot ? 0x3D8BF2 : 0x1E6FD9, enabled ? 1.f : 0.35f));
        if (hot) rt->DrawGeometry(p, B(0xFFFFFF, 0.8f), 1.4f);
        release(p);
        text(label, g_f.row, std::floor(r.left + (w - lw) / 2), r.top, lw + 4.f, h, 0xFFFFFF, enabled ? 1.f : 0.5f);
        if (enabled) a.hits.push_back({r, A_INSTALL});
    }

    void launch_button(float cy) {
        if (a.page >= 4 || plain_page()) return;   // the Home has its own big button; More none; Add mods / Installed none
        const bool starting = game_starting(a);
        const bool enabled = !a.game_running && !starting && a.up_busy != 2;   // not into an update being installed
        const std::wstring label = T(a.game_running ? T_GAME_RUNNING : starting ? T_GAME_STARTING : T_H_LAUNCH);
        const float lw = text_w(label, g_f.footer), kw = enabled ? 22.f + 8.f : 0.f;
        const float w = 18.f + kw + lw + 22.f, h = 36.f;
        const D2D1_RECT_F r = D2D1::RectF(a.W - 36.f - w, cy - h / 2, a.W - 36.f, cy + h / 2);
        const bool hot = enabled && a.mouse.x >= 0 && hit_at(r);
        row_shell(r, hot, false, 8.f, !enabled);
        float x = r.left + 18.f;
        if (enabled) {
            x += keycap(x, cy, keylabel::hint_text(L"L"), false) + 8.f;
            a.hits.push_back({r, A_LAUNCH});
        }
        text(label, g_f.footer, x, cy - 14.f, lw + 4.f, 28.f, hot ? kDark : enabled ? kText : kTextDim);
    }

    // ---- the summary panel at the right ----
    void panel() {
        const float px = 36.f + std::floor((a.W - 72.f) * kListPart) + 48.f, pr = a.W - 36.f;
        const float top = 108.f, bottom = a.H - 100.f;
        a.panel_rect = D2D1::RectF(px, top, pr, bottom);
        const Item* it = a.sel < (int)a.items.size() ? &a.items[a.sel] : nullptr;
        // the band with the section's name
        const std::wstring band = it && !it->reading ? T(category_text(it->c.cat)) : T(T_P_DETAILS);
        panel_band(px, pr, top, band);
        const float y0 = top + 40.f;
        a.panel_view = bottom - y0;
        // what does not fit fades out at the bottom (the wheel scrolls it)
        Fade pf = push_fade(D2D1::RectF(px, y0 - 2.f, pr + 2.f, bottom), 0.f, 0.f, a.panel_h > a.panel_view + 1.f ? 28.f : 0.f);
        float y = y0 - a.panel_scroll;
        const float lx = px + 22.f, vx = px + 32.f, vw = pr - vx - 4.f;
        auto label = [&](TextId id) {
            text(T(id), g_f.label, lx, y, pr - lx, 24.f, kBlue);
            y += 24.f;
        };
        auto value = [&](const std::wstring& s, uint32_t c = 0xE6E6E6) {
            const float h = std::max(21.f, text_h(s, g_f.value_wrap, vw));
            text(s, g_f.value_wrap, vx, y, vw, h + 4.f, c);
            y += h + 1.f;
        };
        auto gapv = [&]() { y += 9.f; };
        if (!it) {
            value(T(T_P_NOTHING), kTextDim);
        } else {
            if (!it->reading && it->c.cat != Category::Unknown && it->c.music != Classification::Series &&
                (it->c.kind == ItemKind::Folder || it->c.kind == ItemKind::Archive)) {
                // the mod's own picture, whole; the box is there from the start (while it is read, and for a mod that has none):
                // nothing under it moves
                Pic& p = picture(it->path, 0, picture_side(512));
                {
                    const float bw = pr - lx - 4.f;
                    // never more than a good third of the panel: the mod's state stays in sight under it
                    const float most = std::min(std::floor(bw * 0.75f), std::floor((bottom - y0) * 0.42f));
                    const float bh = std::min(most, std::floor(p.bmp && p.w > 0 ? bw * p.h / p.w : bw * 9.f / 16.f));
                    const D2D1_RECT_F box = D2D1::RectF(lx, y, lx + bw, y + bh);
                    fill(box, 0x131418);
                    if (p.bmp) {
                        const float k = std::min(bw / p.w, bh / p.h), dw = p.w * k, dh = p.h * k;
                        const float dx = lx + std::floor((bw - dw) / 2), dy = y + std::floor((bh - dh) / 2);
                        rt->DrawBitmap(p.bmp, D2D1::RectF(dx, dy, dx + dw, dy + dh), 1.f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
                    } else {
                        no_picture(box, p.state == Pic::Loading);
                    }
                    rt->DrawRectangle(D2D1::RectF(box.left + 0.5f, box.top + 0.5f, box.right - 0.5f, box.bottom - 0.5f), B(0xFFFFFF, 0.20f), 1.f);
                    y += bh + 12.f;
                }
            }
            if (!it->reading && (it->c.music == Classification::Track || it->c.music == Classification::Series)) {
                // a track: the disc of the series it goes into; a series: its own, as the Music Player shows it
                std::wstring logo;
                uint64_t stamp = 0;
                if (it->c.music == Classification::Series) {
                    if (it->c.kind == ItemKind::Folder) logo = music_series_logo(it->c.copy_root.empty() ? it->path : it->c.copy_root, &stamp);
                    else if (picture(it->path, 0, picture_side(256)).state != Pic::None) logo = it->path;   // an archive's own picture
                } else if (!it->series.empty()) {
                    logo = music_series_logo(a.game_dir + L"\\" + kMusicDir + L"\\" + it->series, &stamp);
                }
                if (logo.empty()) logo = music_default_logo_file();
                Pic& p = picture(logo, stamp, picture_side(256));
                const float r = std::floor(std::min((pr - lx) * 0.22f, (bottom - y0) * 0.16f));
                disc(lx + 4.f + r, y + r + 4.f, r, p.bmp, p.state == Pic::Loading, 3.f);
                y += 2 * r + 22.f;
            }
            label(T_P_NAME);
            value(it->c.name);
            gapv();
            if (it->reading) {
                label(T_P_STATE);
                value(T(T_ST_READING), kTextSoft);
            } else if (it->c.cat == Category::Unknown) {
                label(T_P_WHY);
                value(T(it->c.reason), 0xF0B0B0);
                gapv();
                label(T_P_STATE);
                value(T(T_ST_NOT_PLACED), kTextSoft);
                gapv();
                if (!it->c.found.empty()) {
                    label(T_P_FOUND);
                    for (auto& f : it->c.found) value(T(f));
                }
            } else {
                if (!it->c.characters.empty()) {
                    label(it->c.characters.size() > 1 ? T_P_CHARACTERS : T_P_CHARACTER);
                    std::string who;
                    for (auto& x : it->c.characters) who += (who.empty() ? "" : ", ") + x;
                    value(W8(who));
                    gapv();
                }
                if (it->c.cat == Category::Music && it->c.music != Classification::MusicMod) {
                    label(T_COL_SERIES);
                    value(it->c.music == Classification::Series ? it->c.dest_name : W8(series_name(it->series)),
                          it->c.music == Classification::Track && !it->series.empty() ? kYellow : 0xE6E6E6);
                    if (it->c.music == Classification::Track && it->done != Item::Installed)
                        value(T(T_SERIES_HINT, {kDefaultSeries}), 0x8D92A0);
                    gapv();
                }
                if (it->c.music == Classification::Track || it->c.music == Classification::MusicMod) {
                    // its title in the game, and where it comes from (the file's own name is above)
                    label(T_P_TITLE);
                    value(W8(it->c.title));
                    const int fr = it->c.title_from;
                    value(T(fr == 2 ? T_TITLE_FROM_TAG : fr == 1 ? T_TITLE_FROM_CUT : fr == 3 ? T_TITLE_FROM_MODINFO : T_TITLE_FROM_NAME), 0x8D92A0);
                    gapv();
                }
                label(T_P_DEST);
                value(destination_rel(it->c, it->nsfw));
                gapv();
                label(T_P_STATE);
                switch (it->done) {
                    case Item::Installing: value(T(T_ST_INSTALLING), kText); break;
                    case Item::Installed: value(T(T_ST_INSTALLED), kYellow); break;
                    case Item::Skipped: value(T(T_ST_SKIPPED), 0xA4A7B0); break;
                    case Item::Failed: value(T(T_ST_ERROR, {tr(it->error)}), kRed); break;
                    default: value(it->exists ? T(T_ST_EXISTS) : T(T_ST_READY), it->exists ? 0xE9C46A : kText); break;
                }
                gapv();
                if (it->c.cat == Category::Costume) {
                    label(T_P_NSFW);
                    value(T(it->nsfw ? T_YES : T_NO), it->nsfw ? kYellow : 0xE6E6E6);
                    value(T(it->c.nsfw_why), 0xA9ADB8);
                    value(T(T_NSFW_HINT), 0x8D92A0);
                    gapv();
                }
                label(T_P_FOUND);
                for (auto& f : it->c.found) value(T(f));
            }
        }
        pop_fade(pf);
        a.panel_h = y + a.panel_scroll - y0;
    }

    // ---- the footer: a description line and the key hints ----
    // A series' name being typed: a row of the selected look in place of the footer's line, its caret blinking
    void edit_row() {
        const D2D1_RECT_F r = D2D1::RectF(36.f, a.H - 92.f, a.W - 36.f, a.H - 56.f);
        row_shell(r, true, false, 8.f);
        const std::wstring lab = a.edit == 1 ? T(T_EDIT_NEW) : T(T_EDIT_RENAME, {to_utf8(a.edit_from)});
        const float lw = std::min(text_w(lab, g_f.footer), (r.right - r.left) * 0.45f);
        marquee(lab, g_f.footer, r.left + 18.f, r.top + 4.f, lw, 28.f, kBlueDeep, true, 0);
        const float tx = r.left + 18.f + lw + 14.f, avail = r.right - 18.f - tx;
        const std::wstring v = a.edit_text;
        const float tw = text_w(v, g_f.row);
        const float off = std::max(0.f, tw + 6.f - avail);   // a long name: its end (where one types) stays in sight
        rt->PushAxisAlignedClip(D2D1::RectF(tx, r.top, tx + avail, r.bottom), D2D1_ANTIALIAS_MODE_ALIASED);
        text(v, g_f.row, tx - off, r.top + 3.f, tw + 40.f, 30.f, kDark);
        if (std::fmod(t - a.edit_t0, 1.0) < 0.6) fill(D2D1::RectF(tx - off + tw + 1.f, r.top + 8.f, tx - off + tw + 3.f, r.bottom - 8.f), kBar);
        rt->PopAxisAlignedClip();
        a.animating = true;
    }

    void footer() {
        const float fcy = a.H - 42.f;
        if (a.page == 6) { help_footer(); return; }
        if (a.page == 7) { support_footer(); return; }   // Help: its own keys, no note, no Launch
        if (a.edit) {
            edit_row();
            if (a.inst_note.id != T__COUNT) marquee(T(a.inst_note), g_f.footer, 36.f, a.H - 120.f, a.W - 72.f, 28.f, a.inst_note_error ? kRed : kYellow, true, 0);
            launch_button(fcy);
            float x = hint(38.f, fcy, L"Enter", T(T_H_CONFIRM), A_EDIT_OK);
            hint(x, fcy, L"Esc", T(T_H_CANCEL), A_EDIT_CANCEL);
            return;
        }
        if (a.crop.on) {
            const bool n = a.inst_note.id != T__COUNT;
            marquee(n ? T(a.inst_note) : T(T_CROP_NOTE), g_f.footer, 36.f, a.H - 88.f, a.W - 72.f, 28.f, n ? (a.inst_note_error ? kRed : kYellow) : 0xDADADA, true, 0);
            launch_button(fcy);
            float x = hint(38.f, fcy, L"F", T(T_H_SAVE), A_CROP_SAVE);
            x = hint(x, fcy, L"\u2190\u2191\u2192\u2193", T(T_H_MOVE), A_NONE);
            x = hint(x, fcy, L"+ \u2212", T(T_H_ZOOM), A_NONE);
            x = hint(x, fcy, L"R", T(T_H_CENTRE), A_CROP_CENTRE);
            x = hint(x, fcy, L"B", T(T_H_OTHER_IMAGE), A_CROP_OTHER);
            hint(x, fcy, L"Esc", T(T_H_CANCEL), A_CROP_CANCEL);
            return;
        }
        if (a.page == 5 || (a.page == 4 && !a.home_list && !a.home_news)) return;   // the Home: no key hints, no second button
        const SuiteCheck& up = a.up_check;
        const SelfCheck& me = a.self_check;
        const bool up_row = a.page == 2 && a.opt_sel == OPT_SUITE;   // on the suite's updates row: what it does, and F
        const bool self_row = a.page == 2 && a.opt_sel == OPT_SELF;  // on the sorter's own
        const bool suite_off = suite_shows_off(a), self_off = self_shows_off(a);   // the rows' switches
        const bool crash_row = a.page == 3;
        std::wstring note = T(a.page == 1 ? (is_music(a) ? T_NOTE_MUSIC : fluffy_page(a) ? T_NOTE_FLUFFY : show_page(a) ? (a.show_file ? T_NOTE_SHOW : T_NOTE_SHOW_NOFILE) : T_NOTE_INSTALLED)
                              : a.page == 3 ? (a.crash_sel == CR_DUMP ? T_NOTE_CRASH_DUMP : a.crash.steam_exit ? T_CR_STEAM_EXIT : T_NOTE_CRASH)
                              : a.page == 4 ? (a.home_list ? T_NOTE_HOME_LIST : a.home_done || (a.up_check.state == SuiteCheck::Current && !home_can_add(a)) ? T_NOTE_HOME_DONE : T_NOTE_HOME)
                              : a.page == 8 ? (a.un_stage == 1 ? T_UNINSTALL_RUNNING : T_UN_NOTE_PAGE)
                              : a.page == 9 ? T_HB_NOTE
                              : a.page != 2 ? T_NOTE : up_row ? (suite_off ? T_HOME_OFF : T_NOTE_UPDATES) : self_row ? (self_off ? T_HOME_OFF : T_NOTE_SELF_UPDATES)
                              : a.opt_sel == OPT_STARTUP ? T_NOTE_STARTUP : a.opt_sel == OPT_REMOVE ? T_NOTE_REMOVE : T_NOTE_OPTIONS);
        uint32_t nc = 0xDADADA;
        if (const MusicTrack* mt = a.page == 1 ? music_track_at(a) : nullptr) {
            const std::string f = to_utf8(mt->file);
            const TextId id = mt->title.from == TitleFrom::Tag ? T_I_FILE_TAG : mt->title.from == TitleFrom::NameCut ? T_I_FILE_CUT
                            : mt->title.from == TitleFrom::Modinfo ? T_I_FILE_MODINFO : T_I_FILE_NAME;
            note = T(id, {f});
        }
        if (show_page(a) && a.show_err) { note = T(T_SHOW_UNREADABLE, {win_error(a.show_err)}); nc = kRed; }   // there, but not readable now
        if (a.launch_failed) { note = T(T_NOTE_LAUNCH_FAILED); nc = kRed; }
        else if (a.page <= 1 && a.inst_note.id != T__COUNT) { note = T(a.inst_note); nc = a.inst_note_error ? kRed : kYellow; }
        else if (crash_row && a.crash_busy) note = T(T_CR_MAKING);
        else if (crash_row && a.send_busy) note = T(T_CR_SENDING);
        else if (crash_row && a.crash_note.id != T__COUNT) { note = T(a.crash_note); nc = a.crash_note_error ? kRed : kYellow; }
        else if (a.up_busy == 2) note = progress_text() + L"  " + (a.up_self ? T(T_TITLE) + L" " + W8(me.latest) : L"SF6 OVERDRIVE EDITION " + W8(up.latest));
        else if (a.installing) note = T(T_SUB_INSTALLING) + L"  " + std::to_wstring(a.install_count) + L" / " + std::to_wstring(a.install_total);
        else if (a.page == 8 && a.un_stage == 0 && !a.un_note.empty()) {   // the uninstall: why it cannot start now
            note.clear();
            for (const Msg& m : a.un_note) note += (note.empty() ? L"" : L" ") + T(m);
            nc = a.un_note_error ? kRed : kYellow;
        }
        else if (a.page == 9) {   // More > Hitbox Colours: its own line stays (the game open is no reason to restart it here)
            if (a.hb_note.id != T__COUNT) { note = T(a.hb_note); nc = kRed; }
            else if (!a.game_dir.empty() && !a.hb.installed) { note = T(T_HB_NOT_INSTALLED); nc = kYellow; }
        }
        else if (a.page == 2 && (a.opt_sel == OPT_STARTUP || a.opt_sel == OPT_KEEPEXIST || a.opt_sel == OPT_REMOVE) && a.pc_note.id != T__COUNT) { note = T(a.pc_note); nc = a.pc_note_error ? kRed : kText; }
        else if ((a.page == 2 || a.page == 4) && !a.up_fail.empty()) { note = marked(W8(up_fail_text(a))); nc = kRed; }
        else if (a.page == 4 && a.home_wait) { note = T(T_HOME_CLOSE_GAME); nc = kYellow; }
        else if (a.page == 2 && a.up_note.id != T__COUNT) { note = T(a.up_note); nc = kYellow; }
        else if (pak_note(a.page == 0 && a.install_done_note, &nc, &note)) {}   // pak_build.hpp
        else if (a.page == 0 && a.install_done_note) { note = T(a.game_running ? T_NOTE_DONE_RUNNING : T_NOTE_DONE); nc = kYellow; }
        else if (up.state == SuiteCheck::Available && (up_row || (!up.ignored && a.page != 2 && a.page != 4))) {
            // a release of the suite waits: said on the other pages (not when Ignore was answered in game) and on its own row
            note = T(!up_row ? T_NOTE_UPDATE : a.game_running ? T_NOTE_UPDATE_RUNNING : T_NOTE_UPDATE_HERE, {up.latest});
            nc = kYellow;
        }
        else if (me.state == SelfCheck::Available && (self_row || a.page != 2)) {
            // a version of the sorter itself waits: the same way
            note = T(self_row ? T_NOTE_SELF_UPDATE_HERE : T_NOTE_SELF_UPDATE, {me.latest});
            nc = kYellow;
        }
        else if (((up_row && !suite_off && up.state == SuiteCheck::Failed) || (self_row && !self_off && me.state == SelfCheck::Failed)) && !a.up_busy)
            note = T(T_NOTE_UPDATE_FAILED);
        else if (a.game_running) note = T(T_NOTE_RUNNING);
        if (a.page == 4 && a.home_news) note.clear();
        if (a.page == 8 && a.un_stage >= 2 && nc == 0xDADADA) note.clear();   // the panel says it all
        marquee(note, g_f.footer, 36.f, a.H - 88.f, a.W - 72.f, 28.f, nc, true, 0);
        const float cy = a.H - 42.f;
        launch_button(cy);
        // The keys are the game's own: F confirms, Esc leaves (Enter does what F does)
        float x = 38.f;
        if (is_music(a)) {
            // the music's keys: what the row under the cursor allows
            const MusicSeries* s = music_series_at(a);
            const MusicTrack* mt = music_track_at(a);
            x = hint(x, cy, L"F", T(T_H_OPEN_FOLDER), A_OPEN);
            x = hint(x, cy, L"N", T(T_H_NEW_SERIES), A_NEW_SERIES);
            if (a.inst_grid) x = hint(x, cy, L"B", T(T_H_ADD_TRACKS), A_ADD_TRACKS);
            if (s && !s->folder.empty() && !mt) {
                x = hint(x, cy, L"I", T(T_H_IMAGE), A_IMAGE);
                x = hint(x, cy, L"R", T(T_H_RENAME), A_RENAME);
                x = hint(x, cy, L"Del", T(T_H_REMOVE_SERIES), A_DEL_SERIES);
            }
            if (mt && !mt->mod && a.music.size() > 1) x = hint(x, cy, L"\u2190 \u2192", T(T_H_MOVE_TRACK), A_NONE);
            x = esc_hint(x, cy);
        } else if (a.page == 1) {
            x = hint(x, cy, L"F", T(T_H_OPEN_FOLDER), A_OPEN, a.cat >= 0 && a.cat < (int)a.inst.size() && a.inst[a.cat].present);
            // on a costume's picture: N moves it to the other costume folder (the normal ones <-> the NSFW ones)
            if (nsfw_movable(a)) x = hint(x, cy, L"N", T(a.inst[a.cat].dir == L"costume_mods" ? T_H_MARK_NSFW : T_H_UNMARK_NSFW), A_NSFW);
            // on an outfit's row: H hides it in the game or shows it again; V: the hidden ones only, or all again
            const int oi = out_index(a);
            if (fluffy_page(a)) x = hint(x, cy, L"R", T(T_FLUFFY_ONLY), A_FLUFFY_ONLY);
            if (oi >= 0 && !(a.fluffy_only && fluffy_page(a))) x = hint(x, cy, L"H", T(a.show[oi].shown ? T_H_HIDE : T_H_SHOW), A_SHOW_KEY);
            if (show_page(a) && a.show_file) x = hint(x, cy, L"V", T(a.hidden_only ? T_H_ALL_OUTFITS : T_H_HIDDEN_ONLY), A_HIDDEN_ONLY);
            x = game_hint(x, cy);
            x = esc_hint(x, cy);
        } else if (a.page == 3) {
            x = hint(x, cy, L"F", T(T_H_MAKE_REPORT), A_CRASH, !a.crash_busy && !a.game_dir.empty() && (a.crash.has_log || a.crash.has_dump));
            if (a.crash_last.ok && !a.crash_last.steam_exit) x = hint(x, cy, L"S", T(T_H_SEND), A_SEND, !a.send_busy && !a.crash_busy);
            if (a.crash_last.ok) x = hint(x, cy, L"O", T(T_H_OPEN_FOLDER), A_CRASH_SHOW);
            x = game_hint(x, cy, !a.crash_busy);
            x = esc_hint(x, cy);
        } else if (a.page == 4) {
            if (a.home_list) {
                x = hint(x, cy, L"F", T(T_H_INSTALL), A_HOME_INSTALL, home_preview(a).zips > 0 && !a.installing && a.up_busy != 2);
                x = hint(x, cy, L"\u2190 \u2192", T(T_H_TOGGLE), A_NONE);
                x = hint(x, cy, L"Esc", T(T_H_BACK), A_HOME_BACK);
            } else if (a.home_news) {
                x = hint(x, cy, L"Esc", T(T_H_BACK), A_HOME_BACK);
            } else {
                const SuiteCheck& c = a.up_check;
                TextId f = T_H_CHECK;
                bool on = a.up_busy == 0 || a.home_wait;
                if (a.home_wait) f = T_H_CANCEL;
                else if (a.game_dir.empty()) f = T_H_GAME;
                else if (a.home_done || (c.state == SuiteCheck::Current && a.up_busy == 0 && !home_can_add(a))) { f = T_H_LAUNCH; on = !a.game_running && !game_starting(a) && a.up_busy != 2; }
                else if (c.state == SuiteCheck::NotInstalled || (c.state == SuiteCheck::Current && home_can_add(a))) f = T_H_INSTALL;
                else if (c.state == SuiteCheck::Available) f = T_H_UPDATE;
                x = hint(x, cy, L"F", T(f), A_HOME_MAIN, on && !a.installing);
                if (a.home_done) x = hint(x, cy, L"S", T(T_H_STARTUP), A_STARTUP);
                if (home_list_ready(a) && !a.home_done && c.state != SuiteCheck::Failed && c.state != SuiteCheck::Off)
                    x = hint(x, cy, L"C", T(T_H_CHOOSE), A_HOME_CHOOSE);
                x = game_hint(x, cy, a.up_busy != 2 && !a.home_wait);
                x = esc_hint(x, cy);
            }
        } else if (a.page == 9) {   // More > Hitbox Colours: F goes to the colour's panel, the arrows change a gauge there, R / Del reset
            const bool can = hb_editable(a);
            if (!a.hb_panel) x = hint(x, cy, L"F", T(T_HB_CHANGE_COLOUR), A_UPDATE, can);
            else if (a.hb_row != HB_RESET) x = hint(x, cy, L"\u2190 \u2192", T(T_HB_CHANGE), A_NONE);
            x = hint(x, cy, L"R", T(T_HB_RESET), A_HB_RESET, can && !a.hb.table.is_default(hb_kind(a)));
            x = hint(x, cy, L"Del", T(T_HB_RESET_ALL), A_HB_RESET_ALL, can && !a.hb.table.all_default());
            x = game_hint(x, cy);
            x = esc_hint(x, cy);
        } else if (a.page == 8) {   // More > Uninstall: F starts it (then the panel's button), the arrows switch a row
            if (a.un_stage == 0) {
                x = hint(x, cy, L"F", T(T_V_UNINSTALL), A_UPDATE, un_row_on(a, UN_GO) && !a.un_busy);
                x = hint(x, cy, L"Space", T(T_H_TICK), A_NONE);
                x = game_hint(x, cy);
                x = esc_hint(x, cy);
            } else if (a.un_stage >= 2) {
                x = hint(x, cy, L"F", T(uninstall_button(a)), A_UN_NEXT);
                x = esc_hint(x, cy);
            }
        } else if (a.page == 2) {
            if (a.opt_sel == OPT_SUITE) {   // a row turned off: no F hint, F turns it on (as on Start with Windows)
                if (!suite_shows_off(a))
                    x = hint(x, cy, L"F", T(update_installable(a) ? T_H_UPDATE : T_H_CHECK), A_UPDATE, !a.up_busy && !a.game_dir.empty());
            } else if (a.opt_sel == OPT_SELF) {
                if (!self_shows_off(a)) x = hint(x, cy, L"F", T(self_installable(a) ? T_H_UPDATE : T_H_CHECK), A_UPDATE, !a.up_busy);
            }
            else if (a.opt_sel == OPT_KEEPEXIST)
                x = hint(x, cy, L"F", T(T_V_KEEPEXIST), A_UPDATE, !a.game_dir.empty());
            else if (a.opt_sel == OPT_REMOVE)
                x = hint(x, cy, L"F", T(T_V_REMOVE), A_UPDATE, pc_any());
            else if (a.opt_sel >= OPT_SUPPORT)
                x = hint(x, cy, L"F", T(T_V_OPEN_LINK), A_UPDATE);
            if (a.opt_sel == OPT_SUITE && a.kept_zip) x = hint(x, cy, L"O", T(T_H_SHOW_ZIP), A_ZIP);
            x = game_hint(x, cy, a.up_busy != 2);
            x = esc_hint(x, cy);
        } else if (a.items.empty()) {
            if (!plain_page()) x = hint(x, cy, L"F", T(T_H_BROWSE), A_BROWSE);   // the drop zone has its own Browse button
            x = game_hint(x, cy);
            x = esc_hint(x, cy);
        } else {
            // one mod: its own button is enough; several: all of them at once
            if (const int n = install_all_count(a); n > 1) install_button(cy, n, !a.installing && install_ready(a));
            const Item* si = a.sel < (int)a.items.size() ? &a.items[a.sel] : nullptr;
            if (si && !si->reading && si->c.music == Classification::Track && si->done != Item::Installed && !a.game_dir.empty())
                x = hint(x, cy, L"N", T(T_H_NEW_SERIES), A_NEW_SERIES);
            x = hint(x, cy, L"Del", T(T_H_REMOVE), A_REMOVE, !a.installing);
            x = hint(x, cy, L"B", T(T_H_ADD), A_BROWSE);
            x = esc_hint(x, cy);
        }
    }

    // ---- the context menu (ctx_open): a card-like dark panel, rows like the app's, Delete last and red ----
    void ctx_icon(int icon, float cx, float cy, uint32_t c) {
        const float w = 1.6f;
        if (icon == 0) {   // a folder
            line(cx - 8.f, cy - 5.f, cx - 8.f, cy + 7.f, c, 1.f, w); line(cx - 8.f, cy + 7.f, cx + 8.f, cy + 7.f, c, 1.f, w);
            line(cx + 8.f, cy + 7.f, cx + 8.f, cy - 4.f, c, 1.f, w); line(cx + 8.f, cy - 4.f, cx + 1.f, cy - 4.f, c, 1.f, w);
            line(cx + 1.f, cy - 4.f, cx - 1.f, cy - 7.f, c, 1.f, w); line(cx - 1.f, cy - 7.f, cx - 8.f, cy - 7.f, c, 1.f, w);
            line(cx - 8.f, cy - 7.f, cx - 8.f, cy - 5.f, c, 1.f, w);
        } else if (icon == 1 || icon == 2) {   // an eye (struck through when the mod leaves NSFW)
            rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 9.f, 5.5f), B(c), w);
            rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 2.4f, 2.4f), B(c));
            if (icon == 2) line(cx - 8.f, cy + 8.f, cx + 8.f, cy - 8.f, c, 1.f, w);
        } else {   // a bin
            line(cx - 8.f, cy - 5.f, cx + 8.f, cy - 5.f, c, 1.f, w);
            line(cx - 3.f, cy - 5.f, cx - 3.f, cy - 8.f, c, 1.f, w); line(cx - 3.f, cy - 8.f, cx + 3.f, cy - 8.f, c, 1.f, w);
            line(cx + 3.f, cy - 8.f, cx + 3.f, cy - 5.f, c, 1.f, w);
            line(cx - 6.f, cy - 3.f, cx - 5.f, cy + 8.f, c, 1.f, w); line(cx - 5.f, cy + 8.f, cx + 5.f, cy + 8.f, c, 1.f, w);
            line(cx + 5.f, cy + 8.f, cx + 6.f, cy - 3.f, c, 1.f, w);
        }
    }
    void ctx_menu() {
        if (!a.ctx.open) return;
        // a click anywhere else only closes it: a catch-all under the rows (the last drawn wins)
        a.hits.push_back({D2D1::RectF(0, 0, a.W, a.H), A_CTX_OUT});
        const float al = std::max(0.f, std::min(1.f, float((t - a.ctx.t0) / 0.10)));
        if (al < 1.f) a.animating = true;
        ID2D1Layer* layer = nullptr;
        if (al < 1.f) {
            rt->CreateLayer(&layer);
            rt->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), al), layer);
        }
        const D2D1_RECT_F pr = D2D1::RectF(a.ctx.x, a.ctx.y, a.ctx.x + a.ctx.w, a.ctx.y + a.ctx.h);
        for (int k = 6; k >= 1; --k)   // a soft shadow
            rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(pr.left - k * 2.f, pr.top - k * 2.f + 6.f, pr.right + k * 2.f, pr.bottom + k * 2.f + 6.f), 10.f + k, 10.f + k),
                                     B(0x000000, 0.045f));
        row_shell(pr, false, false, 9.f, true);
        for (int i = 0; i < (int)a.ctx.rows.size(); ++i) {
            const App::CtxRow& cr = a.ctx.rows[i];
            const D2D1_RECT_F r = D2D1::RectF(pr.left + cr.r.left, pr.top + cr.r.top, pr.left + cr.r.right, pr.top + cr.r.bottom);
            if (cr.sep) line(r.left + 6.f, r.top - 5.5f, r.right - 6.f, r.top - 5.5f, 0xFFFFFF, 0.16f);
            const bool hot = i == a.ctx.sel;
            if (hot) row_shell(r, true, false, 6.f);
            const uint32_t c = cr.danger ? (hot ? 0xB3261E : kRed) : (hot ? kDark : kText);
            const bool rtl = language_rtl();
            ctx_icon(cr.icon, rtl ? r.right - 22.f : r.left + 22.f, (r.top + r.bottom) / 2, c);
            const float tx = rtl ? r.left + 10.f : r.left + 42.f;
            text(cr.label, g_f.footer, tx, r.top, r.right - r.left - 52.f, r.bottom - r.top, c);
            a.hits.push_back({r, A_CTX_ROW, i});
        }
        if (layer) { rt->PopLayer(); release(layer); }
    }

    // ---- the dialog (dlg_open): the page dimmed, a centred panel in the Options rows' look, the buttons as rows (focused = white, blue bar) ----
    void dialog() {
        const App::Dlg& d = a.dlg;
        const float al = std::max(0.f, std::min(1.f, float((t - d.t0) / 0.12)));
        if (al < 1.f) a.animating = true;
        ID2D1Layer* layer = nullptr;
        if (al < 1.f) {
            rt->CreateLayer(&layer);
            rt->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), al), layer);
        }
        const bool rtl = language_rtl();
        fill(D2D1::RectF(0, 0, a.W, a.H), 0x05070E, 0.68f);
        const float pw = std::min(d.has_check ? 640.f : 560.f, a.W - 48.f), pad = 30.f, bh = 44.f, bgap = 12.f;   // wider with a row
        const float iw = pw - 2 * pad - 6.f;
        const std::wstring cap = T(T_TITLE);
        const float qh = std::ceil(text_h(d.q, g_f.dlg, iw)) + 4.f;
        const float mh = d.more.empty() ? 0.f : std::ceil(text_h(d.more, g_f.sub_wrap, iw)) + 4.f;
        // the On / Off row (dlg_check) and its muted line
        const float crh = 40.f, cvw = 150.f;
        const float cmh = d.has_check && !d.check_more.empty() ? std::ceil(text_h(d.check_more, g_f.sub_wrap, iw - 36.f)) + 4.f : 0.f;
        const float ch = d.has_check ? 18.f + crh + (cmh > 0 ? 8.f + cmh : 0.f) : 0.f;
        float bw = 120.f;
        for (auto& b : d.btn) bw = std::max(bw, text_w(b, g_f.button) + 48.f);
        const float ph = pad + 20.f + 12.f + qh + (mh > 0 ? 8.f + mh : 0.f) + ch + 26.f + bh + pad;
        const float px = std::floor((a.W - pw) / 2), py = std::max(8.f, std::floor((a.H - ph) / 2));
        const D2D1_RECT_F pr = D2D1::RectF(px, py, px + pw, py + ph);
        for (int k = 6; k >= 1; --k)   // a soft shadow
            rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(pr.left - k * 2.f, pr.top - k * 2.f + 6.f, pr.right + k * 2.f, pr.bottom + k * 2.f + 6.f), 10.f + k, 10.f + k),
                                     B(0x000000, 0.06f));
        row_shell(pr, false, false, 14.f, true);
        fill(rtl ? D2D1::RectF(pr.right - 5.f, pr.top + 14.f, pr.right, pr.bottom - 14.f) : D2D1::RectF(pr.left, pr.top + 14.f, pr.left + 5.f, pr.bottom - 14.f), kBar);
        const float tx = pr.left + pad + (rtl ? 0.f : 6.f);
        float y = pr.top + pad;
        text(cap, g_f.caption, tx, y, iw, 20.f, kBlue);
        y += 20.f + 12.f;
        text(d.q, g_f.dlg, tx, y, iw, qh, kText);
        y += qh;
        if (mh > 0) { y += 8.f; text(d.more, g_f.sub_wrap, tx, y, iw, mh, kTextDim); y += mh; }
        if (d.has_check) {   // the Options rows' On / Off look; a click anywhere on it switches it
            y += 18.f;
            const bool sel = d.focus < 0;
            const D2D1_RECT_F r = D2D1::RectF(tx, y, tx + iw, y + crh);
            row_shell(r, sel, !sel && hit_at(r));
            marquee(d.check_label, g_f.row, r.left + 18.f, y, iw - cvw - 36.f, crh, sel ? kDark : kText, sel, 0);
            value_control(D2D1::RectF(r.right - 6.f - cvw, y, r.right - 6.f, y + crh), T(d.check ? T_V_ON : T_V_OFF), sel, true, 0, false,
                          sel ? kDark : d.check ? kText : kTextDim);
            a.hits.push_back({r, A_DLG_CHECK, 0});
            y += crh;
            if (cmh > 0) { y += 8.f; text(d.check_more, g_f.sub_wrap, r.left + 18.f, y, iw - 36.f, cmh, kTextDim); y += cmh; }
        }
        y += 26.f;
        const int n = (int)d.btn.size();
        const float total = n * bw + (n - 1) * bgap;
        // reading order: the first button at the start edge of the group, the group at the end edge (right; left in Arabic)
        const float gx = rtl ? pr.left + pad : pr.right - pad - total;
        for (int i = 0; i < n; ++i) {
            const float bx = rtl ? gx + (n - 1 - i) * (bw + bgap) : gx + i * (bw + bgap);
            const D2D1_RECT_F r = D2D1::RectF(bx, y, bx + bw, y + bh);
            const bool foc = i == d.focus;
            row_shell(r, foc, !foc && hit_at(r), 9.f);
            text(d.btn[i], g_f.button, r.left, r.top, bw, bh, foc ? kDark : kText);
            a.hits.push_back({r, A_DLG_BTN, i});
        }
        if (layer) { rt->PopLayer(); release(layer); }
    }

    // The tutorial's step: the page darkened but for what the step is about, and a card beside it
    void tour() {
        static const TextId titles[kTourSteps] = { T_TOUR_1_T, T_TOUR_2_T, T_TOUR_3_T, T_TOUR_4_T };
        static const TextId words[kTourSteps] = { T_TOUR_1, T_TOUR_2, T_TOUR_3, T_TOUR_4 };
        const int k = a.tour;
        D2D1_RECT_F r = a.tour_r;
        if (k == 1) {
            const float mid = (112.f + a.H - 104.f) / 2 - 30.f;
            r = a.items.empty() ? D2D1::RectF(44.f, mid - 104.f, a.W - 44.f, mid + 150.f) : a.list_rect;
        } else if (k == 2) {
            r = D2D1::RectF(36.f, 100.f, a.W - 36.f, std::floor(a.H * 0.55f));
        } else if (k == 3) {
            for (auto& h : a.hits) if (h.a == A_TAB && h.item == 6) r = h.r;
        }
        if (r.right <= r.left) r = D2D1::RectF(a.W / 2 - 220.f, a.H * 0.3f, a.W / 2 + 220.f, a.H * 0.3f + 60.f);
        r = D2D1::RectF(std::max(4.f, r.left - 8.f), std::max(4.f, r.top - 6.f), std::min(a.W - 4.f, r.right + 8.f), std::min(a.H - 4.f, r.bottom + 6.f));
        const float dim = 0.74f;
        fill(D2D1::RectF(0, 0, a.W, r.top), 0x05070E, dim);
        fill(D2D1::RectF(0, r.bottom, a.W, a.H), 0x05070E, dim);
        fill(D2D1::RectF(0, r.top, r.left, r.bottom), 0x05070E, dim);
        fill(D2D1::RectF(r.right, r.top, a.W, r.bottom), 0x05070E, dim);
        rt->DrawRectangle(r, B(0x3D8BF2), 2.5f);
        // the page's own buttons rest: only the window's and the card's answer
        std::vector<Hit> keep;
        for (auto& h : a.hits) if (h.a == A_MIN || h.a == A_MAX || h.a == A_CLOSE) keep.push_back(h);
        a.hits.swap(keep);
        const bool rtl = language_rtl(), last = k == kTourSteps - 1;
        const float pw = std::min(560.f, a.W - 48.f), pad = 26.f, iw = pw - 2 * pad, bh = 42.f;
        const std::wstring ti = T(titles[k]), wo = T(words[k]), next = T(last ? T_TOUR_END : T_B_NEXT), skip = T(T_TOUR_SKIP);
        const float wh = std::ceil(text_h(wo, g_f.dlg, iw)) + 4.f, ph = pad + 32.f + 10.f + wh + 22.f + bh + pad;
        // under what it is about, else above it, else over its lower part
        float px = std::floor((r.left + r.right - pw) / 2), py = r.bottom + 16.f;
        if (py + ph > a.H - 8.f) py = r.top - 16.f - ph;
        if (py < 8.f) py = a.H - 16.f - ph;
        px = std::max(24.f, std::min(px, a.W - 24.f - pw));
        const D2D1_RECT_F c = D2D1::RectF(px, py, px + pw, py + ph);
        row_shell(c, false, false, 14.f, true);
        rt->DrawRectangle(D2D1::RectF(c.left - 0.5f, c.top - 0.5f, c.right + 0.5f, c.bottom + 0.5f), B(0xFFFFFF, 0.10f), 1.f);
        fill(rtl ? D2D1::RectF(c.right - 5.f, c.top, c.right, c.bottom - 14.f) : D2D1::RectF(c.left, c.top, c.left + 5.f, c.bottom), kBar);
        float y = c.top + pad;
        const std::wstring n = std::to_wstring(k + 1) + L" / " + std::to_wstring(kTourSteps);
        const float nw = text_w(n, g_f.sub);
        text(ti, g_f.title, rtl ? c.left + pad + nw + 12.f : c.left + pad, y, iw - nw - 12.f, 32.f, 0xFFFFFF);
        text(n, g_f.sub, rtl ? c.left + pad : c.right - pad - nw, y, nw + 2.f, 32.f, kTextDim);
        y += 42.f;
        text(wo, g_f.dlg, c.left + pad, y, iw, wh, kText);
        y += wh + 22.f;
        const float bw = std::max(150.f, text_w(next, g_f.button) + 48.f), sw = text_w(skip, g_f.footer) + 24.f;
        const D2D1_RECT_F b = rtl ? D2D1::RectF(c.left + pad, y, c.left + pad + bw, y + bh) : D2D1::RectF(c.right - pad - bw, y, c.right - pad, y + bh);
        ID2D1PathGeometry* p = poly({D2D1::Point2F(b.left, b.top), D2D1::Point2F(b.right, b.top), D2D1::Point2F(b.right, b.bottom - 9.f),
                                     D2D1::Point2F(b.right - 9.f, b.bottom), D2D1::Point2F(b.left, b.bottom)});
        rt->FillGeometry(p, B(a.mouse.x >= 0 && hit_at(b) ? 0x3D8BF2 : 0x1E6FD9));
        release(p);
        text(next, g_f.button, b.left, b.top, bw, bh, 0xFFFFFF);
        a.hits.push_back({b, A_TOUR_NEXT});
        if (!last) {
            const D2D1_RECT_F q = rtl ? D2D1::RectF(c.right - pad - sw, y, c.right - pad, y + bh) : D2D1::RectF(c.left + pad - 12.f, y, c.left + pad - 12.f + sw, y + bh);
            text(skip, g_f.footer, q.left + 12.f, y, sw, bh, a.mouse.x >= 0 && hit_at(q) ? 0xFFFFFF : kTextSoft);
            a.hits.push_back({q, A_TOUR_SKIP});
        }
    }

    HRESULT all() {
        a.hits.clear();
        a.animating = false;
        rt->BeginDraw();
        rt->SetTransform(D2D1::Matrix3x2F::Identity());
        rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        const POINT mouse0 = a.mouse;
        if (a.dlg.open || a.tour >= 0) a.mouse = {-1, -1};   // nothing of the page lights under a dialog
        a.tour_r = {};
        background();
        header();
        strip();
        if (a.crop.on) crop_page();
        else if (a.page == 1) installed();
        else if (a.page == 2) options();
        else if (a.page == 3) crash_page();
        else if (a.page == 4) { if (a.home_list) home_list_view(); else home(); }
        else if (a.page == 5) more_page();
        else if (a.page == 8) uninstall_page();
        else if (a.page == 9) hitbox_page();
        else if (a.page == 6) help_view();
        else if (a.page == 7) support_view();
        else if (a.items.empty()) drop_zone();
        else { list(); panel(); }
        footer();
        a.mouse = mouse0;
        ctx_menu();
        if (a.tour >= 0) tour();
        if (a.dlg.open) dialog();
        return rt->EndDraw();
    }
};

HRESULT render(App& a, ID2D1RenderTarget* rt) {
    Painter p(rt, a, now_s());
    return p.all();
}

// ---------------------------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------------------------

void ensure_visible(App& a) {
    if (a.page == 2) { opt_visible(a); return; }   // Options: its own rows
    const float rh = 40.f, gap = 8.f, sh = 30.f, sgap = 4.f;
    float y = 0;
    for (int i = 0; i < (int)a.items.size(); ++i) {
        const float h = rh + (item_has_sub(a.items[i]) ? sgap + sh : 0.f);
        if (i == a.sel) {
            const float t0 = y, t1 = y + h;
            if (t0 < a.list_scroll) a.list_scroll = t0;
            if (t1 > a.list_scroll + a.list_view) a.list_scroll = t1 - a.list_view;
            return;
        }
        y += h + gap;
    }
}

void move_sel(App& a, int dir) {
    if (a.items.empty()) return;
    select(a, a.sel + dir);
    ensure_visible(a);
    invalidate(a);
}

// The music's actions, from a key or a click (the key hints)
void music_action(App& a, Action act) {
    const MusicSeries* s = music_series_at(a);
    const bool on_track = music_track_at(a) != nullptr;
    switch (act) {
        case A_NEW_SERIES: begin_edit(a, 1, L""); break;
        case A_RENAME: if (s && !s->folder.empty() && !on_track) begin_edit(a, 2, s->folder); break;
        case A_IMAGE: if (s && !s->folder.empty() && !on_track) open_crop(a, s->folder); break;
        case A_ADD_TRACKS: add_tracks(a); break;
        case A_DEL_SERIES: remove_cells(a, removal_cells(a, -1)); break;   // the cursor's row, or the rows chosen
        default: break;
    }
}

void do_action(App& a, const Hit& h) {
    if (a.edit) {   // a name being typed: its two keys only
        if (h.a == A_EDIT_OK) commit_edit(a);
        else if (h.a == A_EDIT_CANCEL) { a.edit = 0; invalidate(a); }
        else if (h.a == A_MIN || h.a == A_MAX || h.a == A_CLOSE) { a.edit = 0; do_action(a, h); }
        return;
    }
    if (a.crop.on) {
        switch (h.a) {
            case A_CROP_SAVE: crop_save(a); break;
            case A_CROP_CENTRE: crop_centre(a.crop); invalidate(a); break;
            case A_CROP_OTHER: crop_other(a); break;
            case A_CROP_CANCEL: close_crop(a); break;
            case A_MIN: ShowWindow(a.hwnd, SW_MINIMIZE); break;
            case A_MAX: ShowWindow(a.hwnd, IsZoomed(a.hwnd) ? SW_RESTORE : SW_MAXIMIZE); break;
            case A_CLOSE: PostMessageW(a.hwnd, WM_CLOSE, 0, 0); break;
            case A_LAUNCH: launch_game(a); break;
            default: break;
        }
        return;
    }
    if (a.page == 4 && (h.a == A_LEFT || h.a == A_RIGHT || h.a == A_TOGGLE)) { home_toggle(a, h.item, false); return; }   // a mod's choice
    if (a.page == 2 && h.a == A_ROW) { select_option(a, h.item); return; }       // the Options page's rows
    if (a.page == 8 && (h.a == A_ROW || h.a == A_LEFT || h.a == A_RIGHT || h.a == A_TOGGLE)) {   // More > Uninstall: a row ticked / started
        if (a.un_stage != 0 || h.item < 0 || h.item >= UN_ROWS) return;
        if (a.un_sel != h.item) { a.un_sel = h.item; a.sel_t0 = now_s(); }
        if (h.item == UN_GO) uninstall_start(a);
        else un_toggle(a, h.item);
        invalidate(a);
        return;
    }
    if (a.page == 8 && h.a == A_UPDATE) { uninstall_start(a); return; }          // its key hint F
    if (a.page == 9) {   // More > Hitbox Colours: a list row, a row of the panel (sub), its arrows, its gauge, the key hints
        const bool arrows = h.a == A_LEFT || h.a == A_RIGHT;
        if (h.a == A_ROW && !h.sub) { hb_select(a, h.item); return; }
        if (h.a == A_ROW) { hb_focus(a, h.item); if (h.item == HB_RESET) hb_reset(a, hb_kind(a)); return; }
        if (arrows && h.sub) { hb_focus(a, h.item); hb_step(a, h.item, h.a == A_LEFT ? -1 : 1); return; }
        if (h.a == A_HB_GAUGE) {   // its track pressed: the value under the mouse, which then drags it (written when it lets go)
            hb_focus(a, h.item);
            if (hb_editable(a) && a.hwnd) {
                a.hb_drag = h.item;
                hb_set(a, h.item, hb_value_at(a, h.item, a.click_x), false);
                SetCapture(a.hwnd);
            }
            return;
        }
        if (h.a == A_UPDATE) {   // F
            if (!a.hb_panel) hb_focus(a, HB_HUE);
            else if (a.hb_row == HB_RESET) hb_reset(a, hb_kind(a));
            return;
        }
        if (h.a == A_HB_RESET) { hb_reset(a, hb_kind(a)); return; }
        if (h.a == A_HB_RESET_ALL) { hb_reset_all(a); return; }
        if (arrows || h.a == A_TOGGLE) return;
    }
    if (a.page == 2 && (h.a == A_LEFT || h.a == A_RIGHT || h.a == A_TOGGLE) && h.item == OPT_KEEPPAK) {   // keep in the pak
        select_option(a, OPT_KEEPPAK);
        a.keep_pak = !a.keep_pak;
        keep_pak_set(a.keep_pak);
        invalidate(a);
        return;
    }
    if (a.page == 2 && (h.a == A_LEFT || h.a == A_RIGHT || h.a == A_TOGGLE) && h.item == OPT_STARTUP) {   // Start with Windows
        select_option(a, OPT_STARTUP);
        set_startup(a, !a.startup_on);
        return;
    }
    if (a.page == 2 && (h.a == A_LEFT || h.a == A_RIGHT || h.a == A_TOGGLE) && (h.item == OPT_SUITE || h.item == OPT_SELF)) {   // updates
        select_option(a, h.item);
        toggle_auto(a, h.item);
        invalidate(a);
        return;
    }
    if (a.page == 2 && (h.a == A_LEFT || h.a == A_RIGHT || h.a == A_TOGGLE)) {   // its value row: the language
        select_option(a, 0);
        change_language(a, h.a == A_LEFT ? -1 : 1);
        return;
    }
    if (a.page == 3 && h.a == A_ROW) {   // the Crash report page: its rows (a click on the action row makes the report)
        if (a.crash_sel != h.item) { a.crash_sel = h.item; a.sel_t0 = now_s(); }
        if (h.item == CR_MAKE) make_crash_report(a);
        if (h.item == CR_SEND) send_crash_report(a);
        invalidate(a);
        return;
    }
    if (a.page == 3 && (h.a == A_LEFT || h.a == A_RIGHT || h.a == A_TOGGLE)) {   // the dump: Yes / No
        a.crash_sel = CR_DUMP;
        if (a.crash.has_dump && !a.crash_busy) a.crash_dump = !a.crash_dump;
        invalidate(a);
        return;
    }
    switch (h.a) {
        case A_MLEFT: case A_MRIGHT: music_shift(a, h.item, h.a == A_MLEFT ? -1 : 1); break;
        case A_NEW_SERIES:
            if (a.page == 0) begin_edit(a, 1, L"");
            else music_action(a, h.a);
            break;
        case A_RENAME: case A_IMAGE: case A_ADD_TRACKS: case A_DEL_SERIES: music_action(a, h.a); break;
        case A_CRASH: make_crash_report(a); break;
        case A_CRASH_SHOW: show_crash_zip(a); break;
        case A_SEND: send_crash_report(a); break;
        case A_TOUR_NEXT: tour_show(a, a.tour + 1); break;
        case A_TOUR_SKIP: tour_show(a, kTourSteps); break;
        case A_ROW: select(a, h.item); invalidate(a); break;
        case A_LEFT: select(a, h.item); change_value(a, h.item, -1); break;
        case A_RIGHT: case A_TOGGLE: select(a, h.item); change_value(a, h.item, 1); break;
        case A_BROWSE: browse(a); break;
        case A_GAME: pick_game(a); break;
        case A_INSTALL: install_all(a); break;
        case A_ITEM_GO: select(a, h.item); install_item(a, h.item); break;
        case A_REMOVE: remove_selected(a); break;
        case A_QUIT:
            if (a.page == 1 && a.inst_grid) { leave_grid(a); break; }   // Esc in the grid: back to the categories
            if (a.page == 4 && a.home_news) { a.home_news = false; invalidate(a); break; }
            if (a.page == 4 && a.home_list) { home_open_list(a, false); break; }   // in the Home's list: back to the Home
            if (a.page == 9 && a.hb_panel) { hb_select(a, a.hb_sel); break; }      // in a colour's panel: back to the list
            if (a.page != 4) { go_back(a); break; }   // another page: back to where it was opened from
            quit_app(a);   // the Manager ends (the X only hides it near the clock)
            break;
        case A_CLOSE: PostMessageW(a.hwnd, WM_CLOSE, 0, 0); break;
        case A_MIN: ShowWindow(a.hwnd, SW_MINIMIZE); break;
        case A_MAX: ShowWindow(a.hwnd, IsZoomed(a.hwnd) ? SW_RESTORE : SW_MAXIMIZE); break;
        case A_NSFW: move_nsfw_selected(a); break;
        case A_TAB:
            if (h.item < 0) step_page(a, h.item == -1 ? -1 : 1);
            else if (h.item == 6 && a.page == 6) { help_enter(a); invalidate(a); }   // the Help tab again: back to the guide's home
            else set_page(a, h.item);
            break;   // Q, E, a tab
        case A_CAT: select_category(a, h.item); break;
        case A_CELL:
            // the keys as the click carried them (MK_*): the window's own key state misses a Ctrl pressed before it had the focus
            if ((a.click_keys & MK_CONTROL) || (GetKeyState(VK_CONTROL) & 0x8000)) { inst_toggle_multi(a, h.item); break; }   // Ctrl: add or take away this card
            if (((a.click_keys & MK_SHIFT) || (GetKeyState(VK_SHIFT) & 0x8000)) && a.inst_grid) { inst_range_multi(a, h.item); break; }   // Shift: from the cursor to it
            if (!a.inst_grid || a.inst_sel != h.item) a.sel_t0 = now_s();
            a.inst_multi.clear();
            a.inst_grid = true;
            a.inst_sel = h.item;
            invalidate(a);
            break;
        case A_SHOW:   // an outfit's row: switched (Ctrl / Shift: the card chosen, as a click on it)
            if ((a.click_keys & (MK_CONTROL | MK_SHIFT)) || (GetKeyState(VK_CONTROL) & 0x8000) || (GetKeyState(VK_SHIFT) & 0x8000)) {
                Hit c = h;
                c.a = A_CELL;
                do_action(a, c);
                break;
            }
            show_toggle(a, h.item, h.row);
            break;
        case A_SHOW_KEY: show_toggle(a, -1, -1); break;
        case A_HIDDEN_ONLY: hidden_only_toggle(a); break;
        case A_FLUFFY_ONLY: fluffy_only_toggle(a); break;
        case A_DLG_BTN: dlg_press(a, h.item); break;
        case A_DLG_CHECK: dlg_focus(a, -1); a.dlg.check = !a.dlg.check; break;
        case A_CTX_OUT: ctx_close(a); break;   // a click outside the menu only closes it
        case A_CTX_ROW: ctx_run(a, h.item); break;
        case A_DEL: remove_cells(a, removal_cells(a, h.item)); break;
        case A_UNDO: undo_removal(a); break;
        case A_LOST_REINSTALL: lost_reinstall(a, h.item); break;
        case A_LOST_REMOVE: lost_remove(a, h.item); break;
        case A_ADD_LINK: set_page(a, 0); break;
        case A_OPEN: open_category(a); break;
        case A_LAUNCH: launch_game(a); break;
        case A_UPDATE: update_action(a); break;
        case A_ZIP: show_zip(a); break;
        case A_HOME_MAIN: home_main(a); break;
        case A_HOME_CHOOSE: home_open_list(a, true); break;
        case A_HOME_BACK: a.home_news = false; home_open_list(a, false); break;
        case A_MORE: set_page(a, 5); break;
        case A_HBACK: go_back(a); break;
        case A_HOME_NEWS: a.home_news = true; invalidate(a); break;
        case A_HOME_PLAY: launch_game(a); break;
        case A_MORE_ROW: more_activate(a, h.item); break;
        case A_UN_NEXT: uninstall_next(a); break;
        case A_HELP_XLINK: if (h.item >= 0 && h.item < (int)a.help_x.size()) { const std::string u = a.help_x[h.item].url; help_target(a, u); } break;
        case A_HELP_LINK: if (h.item >= 0 && h.item < (int)a.help_t.size()) { const std::string u = a.help_t[h.item].url; a.help_focus = h.item; help_target(a, u); } break;
        case A_HELP_PREV: help_step(a, -1); break;
        case A_HELP_NEXT: help_step(a, 1); break;
        case A_HELP_ZOOM: a.help_zoom = std::max(0, h.item); invalidate(a); break;
        case A_HELP_ZCLOSE: a.help_zoom = -1; invalidate(a); break;
        case A_HELP_PAD: help_pad_toggle(a); break;
        case A_HELP_ACT: help_activate(a); break;
        case A_HOME_INSTALL: home_install(a, true); break;
        case A_HOME_ROW: home_toggle(a, h.item, true); break;   // a click: the row selected; on the INSTALL row, the install
        case A_STARTUP: set_startup(a, !a.startup_on); break;
        default: break;
    }
}

const Hit* hit_test(App& a, float x, float y) {
    // the last drawn wins (drawn on top): value arrows before their row
    for (int i = (int)a.hits.size() - 1; i >= 0; --i) {
        const Hit& h = a.hits[i];
        if (h.a == A_NONE) continue;
        if (a.dlg.open && h.a != A_DLG_BTN && h.a != A_DLG_CHECK && h.a != A_CLOSE) continue;   // a dialog open: only its buttons, its row and the window's close
        if (x >= h.r.left && x < h.r.right && y >= h.r.top && y < h.r.bottom) {
            if (h.a == A_ROW || h.a == A_LEFT || h.a == A_RIGHT || h.a == A_TOGGLE || h.a == A_HOME_ROW) {
                const D2D1_RECT_F& lr = a.list_rect;
                if (y < lr.top || y >= lr.bottom) continue;
            }
            return &h;
        }
    }
    return nullptr;
}

float dip_scale(HWND h) { return GetDpiForWindow(h) / 96.f; }

bool in_buttons(App& a, float x, float y) {
    for (auto& h : a.hits)
        if ((h.a == A_MIN || h.a == A_MAX || h.a == A_CLOSE || h.a == A_GAME || h.a == A_TAB || h.a == A_MORE || h.a == A_HBACK) && x >= h.r.left && x < h.r.right && y >= h.r.top && y < h.r.bottom) return true;
    return false;
}

// SF6_MODSORTER_DIAG=1: the window's drawing set-up and first presents, written to %TEMP%\SF6_ModSorter_diag.log (a window
// that shows nothing on a PC: what Direct2D, the window and Windows' compositor say)
bool diag_on() {
    static const int on = [] { wchar_t b[8]; return GetEnvironmentVariableW(L"SF6_MODSORTER_DIAG", b, 8) && b[0] == L'1' ? 1 : 0; }();
    return on != 0;
}
void diag(const char* fmt, ...) {
    wchar_t tmp[MAX_PATH + 1];
    if (!GetTempPathW(MAX_PATH + 1, tmp)) return;
    FILE* f = nullptr;
    if (_wfopen_s(&f, (std::wstring(tmp) + L"SF6_ModSorter_diag.log").c_str(), L"a") || !f) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}

void create_rt(App& a) {
    if (a.rt) return;
    RECT rc;
    GetClientRect(a.hwnd, &rc);
    const float dpi = (float)GetDpiForWindow(a.hwnd);
    D2D1_RENDER_TARGET_PROPERTIES p = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
                                                                   D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), dpi, dpi);
    const HRESULT hr = g_d2d->CreateHwndRenderTarget(p, D2D1::HwndRenderTargetProperties(a.hwnd, D2D1::SizeU(rc.right, rc.bottom)), &a.rt);
    if (diag_on()) {
        RECT wr{};
        GetWindowRect(a.hwnd, &wr);
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(MonitorFromWindow(a.hwnd, MONITOR_DEFAULTTONULL) ? MonitorFromWindow(a.hwnd, MONITOR_DEFAULTTONEAREST) : nullptr, &mi);
        BOOL cloaked = FALSE;
        DwmGetWindowAttribute(a.hwnd, 14 /* DWMWA_CLOAKED */, &cloaked, sizeof cloaked);
        diag("render target: hr=%08lx size %ldx%ld dpi %.0f; window %ld,%ld..%ld,%ld on a monitor: %s (%ld,%ld..%ld,%ld); visible %d, cloaked %d, zoomed %d",
             (unsigned long)hr, rc.right, rc.bottom, dpi, wr.left, wr.top, wr.right, wr.bottom,
             MonitorFromWindow(a.hwnd, MONITOR_DEFAULTTONULL) ? "yes" : "NO", mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right,
             mi.rcMonitor.bottom, (int)IsWindowVisible(a.hwnd), (int)cloaked, (int)IsZoomed(a.hwnd));
    }
}

// The window drawn through its DC: a DC target bound to the paint's DC (the same drawing, copied in by GDI)
void paint_dc(App& a, HDC hdc) {
    if (!a.dcrt) {
        const float dpi = (float)GetDpiForWindow(a.hwnd);
        D2D1_RENDER_TARGET_PROPERTIES p = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
                                                                       D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), dpi, dpi);
        const HRESULT hr = g_d2d->CreateDCRenderTarget(&p, &a.dcrt);
        diag("DC target: hr=%08lx", (unsigned long)hr);
        if (!a.dcrt) return;
    }
    RECT rc;
    GetClientRect(a.hwnd, &rc);
    if (FAILED(a.dcrt->BindDC(hdc, &rc))) return;
    if (render(a, a.dcrt) == D2DERR_RECREATE_TARGET) {
        drop_pictures(a, false);
        release(a.dcrt);
    }
}

bool needs_timer(App& a) {
    if (a.installing || a.loading || a.up_busy || a.crash_busy || a.send_busy || a.edit) return true;
    for (auto& it : a.items) if (it.reading || it.done == Item::Installing) return true;
    return a.animating;   // a marquee scrolling
}

LRESULT CALLBACK wnd_proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    App& a = g_app;
    switch (m) {
    case WM_NCCALCSIZE:
        if (wp) {
            // no Windows frame: the whole window is ours; maximised, keep it inside the monitor
            if (IsZoomed(h)) {
                NCCALCSIZE_PARAMS* p = reinterpret_cast<NCCALCSIZE_PARAMS*>(lp);
                const UINT dpi = GetDpiForWindow(h);
                const int f = GetSystemMetricsForDpi(SM_CXFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
                const int fy = GetSystemMetricsForDpi(SM_CYFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
                p->rgrc[0].left += f; p->rgrc[0].right -= f; p->rgrc[0].top += fy; p->rgrc[0].bottom -= fy;
                // Windows puts a maximised window on the monitor's work area (the taskbar stays in sight). An auto-hidden
                // taskbar is not out of the work area: it comes back when the mouse reaches its edge, which a window
                // covering that edge would stop, so the client area leaves it one pixel there.
                APPBARDATA ab{sizeof ab};
                if (SHAppBarMessage(ABM_GETSTATE, &ab) & ABS_AUTOHIDE) {
                    MONITORINFO mi{sizeof mi};
                    GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi);
                    const UINT edges[4] = {ABE_LEFT, ABE_TOP, ABE_RIGHT, ABE_BOTTOM};
                    for (UINT e : edges) {
                        APPBARDATA q{sizeof q};
                        q.uEdge = e;
                        q.rc = mi.rcMonitor;
                        if (!SHAppBarMessage(ABM_GETAUTOHIDEBAREX, &q)) continue;
                        if (e == ABE_LEFT) p->rgrc[0].left += 1;
                        else if (e == ABE_TOP) p->rgrc[0].top += 1;
                        else if (e == ABE_RIGHT) p->rgrc[0].right -= 1;
                        else p->rgrc[0].bottom -= 1;
                    }
                }
            }
            return 0;
        }
        break;
    case WM_NCHITTEST: {
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(h, &pt);
        RECT rc;
        GetClientRect(h, &rc);
        const float s = dip_scale(h);
        const int b = int(6 * s);
        if (!IsZoomed(h)) {
            const bool l = pt.x < b, r = pt.x >= rc.right - b, t = pt.y < b, bo = pt.y >= rc.bottom - b;
            if (t && l) return HTTOPLEFT;
            if (t && r) return HTTOPRIGHT;
            if (bo && l) return HTBOTTOMLEFT;
            if (bo && r) return HTBOTTOMRIGHT;
            if (l) return HTLEFT;
            if (r) return HTRIGHT;
            if (t) return HTTOP;
            if (bo) return HTBOTTOM;
        }
        const float x = pt.x / s, y = pt.y / s;
        if (y < 46.f && !in_buttons(a, x, y)) return HTCAPTION;
        return HTCLIENT;
    }
    case WM_ACTIVATE: {
        MARGINS mg{0, 0, 0, 1};
        DwmExtendFrameIntoClientArea(h, &mg);
        if (LOWORD(wp) == WA_INACTIVE) ctx_close(a);   // the window loses focus: the menu closes
        if (LOWORD(wp) == WA_INACTIVE && a.page == 9) hb_flush(a);   // and a held arrow key's change is written (its release goes elsewhere)
        if (LOWORD(wp) != WA_INACTIVE) {
            refresh_exists(a);
            if (a.page == 1) scan_installed(a);
            check_game(a, true);
            invalidate(a);
        }
        break;
    }
    case WM_GETMINMAXINFO: {
        MINMAXINFO* mm = reinterpret_cast<MINMAXINFO*>(lp);
        const float s = h ? dip_scale(h) : 1.f;
        mm->ptMinTrackSize.x = LONG(900 * s);
        mm->ptMinTrackSize.y = LONG(580 * s);
        return 0;
    }
    case WM_DPICHANGED: {
        const RECT* r = reinterpret_cast<const RECT*>(lp);
        SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        if (a.rt) a.rt->SetDpi((float)HIWORD(wp), (float)HIWORD(wp));
        if (a.dcrt) a.dcrt->SetDpi((float)HIWORD(wp), (float)HIWORD(wp));
        set_window_icons(a);
        if (a.tray) tray_add(a);   // the icon near the clock at the new DPI's size
        return 0;
    }
    case WM_SIZE:
        ctx_close(a);
        if (a.rt) a.rt->Resize(D2D1::SizeU(LOWORD(lp), HIWORD(lp)));
        {
            const float s = dip_scale(h);
            a.W = LOWORD(lp) / s;
            a.H = HIWORD(lp) / s;
        }
        invalidate(a);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(h, &ps);
        if (a.use_dc) {
            // drawn into the window's own DC (GDI shows it): the window's own target was never shown (paint_dc)
            paint_dc(a, ps.hdc);
            EndPaint(h, &ps);
            return 0;
        }
        create_rt(a);
        if (a.rt) {
            const HRESULT hr = render(a, a.rt);
            const bool occluded = SUCCEEDED(hr) && (a.rt->CheckWindowState() & D2D1_WINDOW_STATE_OCCLUDED) && IsWindowVisible(h) && !IsIconic(h);
            if (diag_on()) {   // the first presents: what EndDraw said, and what the window's own surface now holds
                static int n = 0;
                if (n < 4) {
                    ++n;
                    HDC dc = GetDC(h);
                    const COLORREF px = GetPixel(dc, 60, 130), px2 = GetPixel(dc, 600, 400);
                    ReleaseDC(h, dc);
                    diag("present %d: EndDraw hr=%08lx, occluded %d, the window's pixels (60,130)=%06lx (600,400)=%06lx (the drawing's are 23242a-ish)",
                         n, (unsigned long)hr, (int)occluded, (unsigned long)px, (unsigned long)px2);
                }
            }
            // Direct2D says the window is hidden and shows nothing, while it is on screen (seen on PC3: Windows 11 build
            // 26300): from the second such paint on, the window is drawn into its DC instead, for good
            if (occluded && ++a.occluded_paints >= 2) {
                a.use_dc = true;
                diag("the window's target reports it occluded while it is visible: drawn through its DC from now on");
                drop_pictures(a, false);
                release(a.rt);
                InvalidateRect(h, nullptr, FALSE);
            } else if (!occluded) {
                a.occluded_paints = 0;
            }
            if (hr == D2DERR_RECREATE_TARGET) {   // made again at the next paint, the pictures' bitmaps with it
                drop_pictures(a, false);
                release(a.rt);
            }
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_TIMER: {
        if (wp == 8) { finalize_removals(a); return 0; }   // the Undo bar ended: the removal is final
        if (wp == 7) { KillTimer(h, 7); push_kick(a); return 0; }   // the announced release's manifest was not there: again
        if (wp == 6) { queue_update_check(a, false); return 0; }   // every 6 hours (a release has no event to wait on)
        static bool was_starting = false;
        const bool starting = game_starting(a);
        const bool changed = check_game(a);
        if (changed && !a.game_running) {
            if (a.home_wait && !a.game_wait) game_gone(a);   // no wait could be placed on its process: this look says it
            else queue_update_check(a, false);                // the game was closed: it may have updated itself
        }
        if (changed || starting != was_starting || needs_timer(a)) invalidate(a);
        was_starting = starting;
        return 0;
    }
    case WM_MOUSEMOVE: {
        const float s = dip_scale(h);
        a.mouse = {LONG(GET_X_LPARAM(lp) / s), LONG(GET_Y_LPARAM(lp) / s)};
        if (a.ctx.open) a.ctx.sel = ctx_row_at(a, (float)a.mouse.x, (float)a.mouse.y);   // the row under the pointer is lit
        if (a.dlg.open)   // the button under the pointer takes the focus
            if (const Hit* hit = hit_test(a, (float)a.mouse.x, (float)a.mouse.y)) {
                if (hit->a == A_DLG_BTN && a.dlg.focus != hit->item) dlg_focus(a, hit->item);
                else if (hit->a == A_DLG_CHECK && a.dlg.focus != -1) dlg_focus(a, -1);
            }
        if (a.hb_drag >= 0) hb_set(a, a.hb_drag, hb_value_at(a, a.hb_drag, GET_X_LPARAM(lp) / s), false);   // a gauge held: it follows
        if (a.crop.drag && a.crop.k > 0) {
            App::Crop& c = a.crop;
            c.cx = c.cx0 + (GET_X_LPARAM(lp) / s - c.mx0) / c.k;
            c.cy = c.cy0 + (GET_Y_LPARAM(lp) / s - c.my0) / c.k;
            crop_clamp(c);
        }
        if (!a.tracking) {
            TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0};
            TrackMouseEvent(&t);
            a.tracking = true;
        }
        invalidate(a);
        return 0;
    }
    case WM_MOUSELEAVE:
        a.mouse = {-1, -1};
        a.tracking = false;
        invalidate(a);
        return 0;
    case WM_LBUTTONDOWN: {
        const float s = dip_scale(h);
        const float x = GET_X_LPARAM(lp) / s, y = GET_Y_LPARAM(lp) / s;
        if (a.inst_note.id != T__COUNT && !a.edit) { a.inst_note = Msg(); invalidate(a); }
        if (const Hit* hit = hit_test(a, x, y)) { Hit copy = *hit; a.click_keys = wp; a.click_x = x; do_action(a, copy); a.click_keys = 0; return 0; }
        if (a.dlg.open) return 0;
        App::Crop& c = a.crop;
        if (c.on && x >= c.box.left && x < c.box.right && y >= c.box.top && y < c.box.bottom && c.k > 0) {
            // a press outside the square puts it there first; then it follows the mouse
            const double px = (x - c.box.left) / c.k, py = (y - c.box.top) / c.k;
            if (std::fabs(px - c.cx) > c.side / 2 || std::fabs(py - c.cy) > c.side / 2) { c.cx = px; c.cy = py; crop_clamp(c); }
            c.drag = true;
            c.mx0 = x; c.my0 = y; c.cx0 = c.cx; c.cy0 = c.cy;
            SetCapture(h);
            invalidate(a);
        }
        return 0;
    }
    case WM_RBUTTONUP: {
        const float sc = dip_scale(h);
        const float x = GET_X_LPARAM(lp) / sc, y = GET_Y_LPARAM(lp) / sc;
        const bool was = a.ctx.open;
        ctx_close(a);
        if (a.page == 1 && !a.edit && !a.crop.on)
            for (int k = (int)a.hits.size() - 1; k >= 0; --k) {   // what is under the pointer, the menu's own catch-all left out
                const Hit& hh = a.hits[k];
                if (hh.a == A_NONE || hh.a == A_CTX_OUT || hh.a == A_CTX_ROW) continue;
                if (x >= hh.r.left && x < hh.r.right && y >= hh.r.top && y < hh.r.bottom) {
                    if (hh.a == A_SHOW) { a.out_cell = hh.item; a.out_row = hh.row; }   // on an outfit's row: the menu is for that outfit
                    if (hh.a == A_CELL || hh.a == A_DEL || hh.a == A_SHOW) ctx_open(a, hh.item, x, y);
                    break;
                }
            }
        (void)was;
        return 0;
    }
    case WM_LBUTTONUP:
        if (a.crop.drag) { a.crop.drag = false; ReleaseCapture(); invalidate(a); }
        if (a.hb_drag >= 0) { hb_drag_end(a); ReleaseCapture(); }   // the gauge let go: its value is written
        return 0;
    case WM_CAPTURECHANGED:
        a.crop.drag = false;
        hb_drag_end(a);
        return 0;
    case WM_CHAR:
        // a series' name being typed: the characters a folder name may hold (Enter, Esc and Backspace are WM_KEYDOWN's)
        if (a.edit && wp >= 0x20 && music_name_char_ok((wchar_t)wp) && a.edit_text.size() < 100) {
            a.edit_text.push_back((wchar_t)wp);
            a.edit_t0 = now_s();
            invalidate(a);
        }
        return 0;
    case WM_MOUSEWHEEL: {
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(h, &pt);
        const float s = dip_scale(h);
        const float x = pt.x / s, d = -GET_WHEEL_DELTA_WPARAM(wp) / 120.f * 72.f;
        if (a.dlg.open) return 0;
        ctx_close(a);   // a scroll closes the menu
        if (a.crop.on) { crop_zoom(a, std::pow(0.92, GET_WHEEL_DELTA_WPARAM(wp) / 120.0)); return 0; }   // up: closer in
        if (a.page == 6) {   // Help: the page, or the list, scrolls
            if (a.help_zoom < 0) { a.help_scroll = std::max(0.f, std::min(a.help_scroll + d, std::max(0.f, a.help_h - a.help_view))); invalidate(a); }
            return 0;
        }
        if (a.page == 2) { a.opt_scroll = std::max(0.f, std::min(a.opt_scroll + d, std::max(0.f, a.opt_h - a.opt_view))); invalidate(a); return 0; }
        if (a.page == 5 || a.page == 7 || a.page == 8) return 0;
        if (a.page == 9) { a.hb_scroll = std::max(0.f, std::min(a.hb_scroll + d, std::max(0.f, a.hb_h - a.hb_view))); invalidate(a); return 0; }
        if (a.page == 4) {
            if (a.home_list) { a.home_scroll = std::max(0.f, std::min(a.home_scroll + d, std::max(0.f, a.home_h - a.home_view))); invalidate(a); }
            return 0;
        }
        if (a.page == 1 || x >= a.panel_rect.left) a.panel_scroll = std::max(0.f, std::min(a.panel_scroll + d, std::max(0.f, a.panel_h - a.panel_view)));
        else a.list_scroll = std::max(0.f, std::min(a.list_scroll + d, std::max(0.f, a.list_h - a.list_view)));
        invalidate(a);
        return 0;
    }
    case WM_KEYUP:   // More > Hitbox Colours: an arrow key held on a gauge is let go, its value is written
        if (a.page == 9) hb_flush(a);
        break;
    case WM_SYSKEYDOWN:   // Shift+F10 comes as a system key
        if (wp == VK_F10 && (GetKeyState(VK_SHIFT) & 0x8000)) { ctx_open_at_cursor(a); return 0; }
        break;
    case WM_NCLBUTTONDOWN: case WM_NCRBUTTONDOWN:   // a click on the title bar: the menu closes
        ctx_close(a);
        break;
    case WM_INPUTLANGCHANGE:   // the keyboard layout changed: the key hints are asked again
        keylabel::layout_changed();
        invalidate(a);
        break;
    case WM_KEYDOWN:
        // a letter key is bound by its position (scan code), whatever the layout: on AZERTY the key at the Q position is labelled A, and it is the one that acts as Q
        wp = keylabel::physical(wp, lp, (GetKeyState(VK_CONTROL) & 0x8000) || (GetKeyState(VK_MENU) & 0x8000));
        if (a.dlg.open) {   // the dialog has the keys: Left / Right / Tab (Up / Down with an On / Off row), Enter / Space / F, Esc = No
            App::Dlg& d = a.dlg;
            const int n = (int)d.btn.size();
            const bool rpt = (lp & (1 << 30)) != 0, rtl = language_rtl(), row = d.has_check && d.focus < 0;
            if (wp == VK_ESCAPE) dlg_close(a);
            else if (d.has_check && (wp == VK_UP || wp == VK_DOWN)) {
                if (row && wp == VK_DOWN) dlg_focus(a, std::min(d.last_btn, n - 1));
                else if (!row && wp == VK_UP) dlg_focus(a, -1);
            } else if (row && (wp == VK_LEFT || wp == VK_RIGHT || wp == VK_RETURN || wp == VK_SPACE || wp == 'F')) {
                if (!rpt) { d.check = !d.check; invalidate(a); }   // the row's On / Off
            } else if (wp == VK_LEFT || wp == VK_RIGHT) {
                const int step = (wp == VK_RIGHT) != rtl ? 1 : -1;
                d.focus = (d.focus + step + n) % n;
                invalidate(a);
            } else if (wp == VK_TAB) {   // through the row too
                const int m = n + (d.has_check ? 1 : 0), k = d.focus + (d.has_check ? 1 : 0);
                dlg_focus(a, (k + ((GetKeyState(VK_SHIFT) & 0x8000) ? m - 1 : 1)) % m - (d.has_check ? 1 : 0));
            } else if ((wp == VK_RETURN || wp == VK_SPACE || wp == 'F') && !rpt) dlg_press(a, d.focus);
            return 0;
        }
        if (a.tour >= 0) {   // the tutorial has the keys: Enter / Space / F / Right the next step, Left the one before, Esc the end
            if (!(lp & (1 << 30))) {
                if (wp == VK_ESCAPE) tour_show(a, kTourSteps);
                else if (wp == VK_LEFT && a.tour > 0) tour_show(a, a.tour - 1);
                else if (wp == VK_RETURN || wp == VK_SPACE || wp == 'F' || wp == VK_RIGHT) tour_show(a, a.tour + 1);
            }
            return 0;
        }
        if (a.ctx.open) {   // the menu has the keys: Up / Down, Enter, Esc; any other key closes it
            const int n = (int)a.ctx.rows.size();
            if (wp == VK_ESCAPE) ctx_close(a);
            else if (wp == VK_DOWN) { a.ctx.sel = a.ctx.sel < 0 ? 0 : (a.ctx.sel + 1) % n; invalidate(a); }
            else if (wp == VK_UP) { a.ctx.sel = a.ctx.sel < 0 ? n - 1 : (a.ctx.sel + n - 1) % n; invalidate(a); }
            else if (wp == VK_RETURN || wp == VK_SPACE) { if (a.ctx.sel >= 0) ctx_run(a, a.ctx.sel); }
            else if (wp != VK_SHIFT && wp != VK_CONTROL && wp != VK_MENU) ctx_close(a);
            return 0;
        }
        if (wp == VK_APPS || (wp == VK_F10 && (GetKeyState(VK_SHIFT) & 0x8000))) { ctx_open_at_cursor(a); return 0; }   // Menu key, Shift+F10
        if (a.edit) {   // a series' name being typed: every other key is a letter (WM_CHAR)
            if (wp == VK_RETURN) commit_edit(a);
            else if (wp == VK_ESCAPE) { a.edit = 0; a.inst_note = Msg(); invalidate(a); }
            else if (wp == VK_BACK && !a.edit_text.empty()) {
                a.edit_text.pop_back();
                if (!a.edit_text.empty() && a.edit_text.back() >= 0xD800 && a.edit_text.back() < 0xDC00) a.edit_text.pop_back();
                a.edit_t0 = now_s();
                invalidate(a);
            } else if (wp == 'V' && (GetKeyState(VK_CONTROL) & 0x8000) && OpenClipboard(h)) {   // Ctrl+V: a name pasted
                if (HANDLE d = GetClipboardData(CF_UNICODETEXT)) {
                    if (const wchar_t* p = static_cast<const wchar_t*>(GlobalLock(d))) {
                        for (; *p && a.edit_text.size() < 100; ++p) if (music_name_char_ok(*p)) a.edit_text.push_back(*p);
                        GlobalUnlock(d);
                    }
                }
                CloseClipboard();
                invalidate(a);
            }
            return 0;
        }
        if (a.inst_note.id != T__COUNT) { a.inst_note = Msg(); invalidate(a); }   // the last move's note: until the next key or click
        if (a.crop.on) {
            const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            const double st = shift ? 0.10 : 0.02;
            switch (wp) {
                case VK_LEFT: crop_move(a, -st, 0); break;
                case VK_RIGHT: crop_move(a, st, 0); break;
                case VK_UP: crop_move(a, 0, -st); break;
                case VK_DOWN: crop_move(a, 0, st); break;
                case VK_ADD: case VK_OEM_PLUS: case VK_PRIOR: crop_zoom(a, 0.92); break;
                case VK_SUBTRACT: case VK_OEM_MINUS: case VK_NEXT: crop_zoom(a, 1 / 0.92); break;
                case 'R': crop_centre(a.crop); invalidate(a); break;
                case 'B': crop_other(a); break;
                case VK_RETURN: case 'F': if (!(lp & (1 << 30))) crop_save(a); break;
                case VK_ESCAPE: close_crop(a); break;
                default: break;
            }
            return 0;
        }
        if (wp == VK_F1 && a.page != 6) { set_page(a, 6); return 0; }   // F1: the guide, from any page
        if (a.page == 7) {   // Support me: the buttons only; every key here is in the footer
            const bool once = !(lp & (1 << 30)), shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            switch (wp) {
                case VK_ESCAPE: case VK_BACK: if (once) go_back(a); break;
                case VK_UP: case VK_DOWN: case VK_LEFT: case VK_RIGHT:
                    if (!help_arrow(a, wp == VK_LEFT ? 0 : wp == VK_RIGHT ? 1 : wp == VK_UP ? 2 : 3) && a.help_focus < 0 && !a.help_t.empty()) { a.help_focus = 0; invalidate(a); }
                    break;
                case VK_TAB: help_tab(a, shift ? -1 : 1); break;
                case 'Q': if (once) step_page(a, -1); break;
                case 'E': if (once) step_page(a, 1); break;
                case VK_RETURN: case 'F': if (once) help_activate(a); break;
                default: break;
            }
            return 0;
        }
        if (a.page == 6) {   // Help: the same keys in every view (home, chapter, page, full-size picture); the footer shows exactly these
            const bool once = !(lp & (1 << 30)), shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0, rtl = language_rtl();
            const float most = std::max(0.f, a.help_h - a.help_view), pg = std::max(60.f, a.help_view - 60.f);
            auto scroll = [&](float d) { a.help_scroll = std::max(0.f, std::min(a.help_scroll + d, most)); invalidate(a); };
            const guide::Page* cur = a.help.pages.empty() ? nullptr : &a.help.pages[std::min(a.help_page, (int)a.help.pages.size() - 1)];
            if (a.help_zoom >= 0) {   // a picture full size: Left / Right the page's other pictures, Esc / Backspace / Z / Enter / F / Space close
                const int n = cur ? (int)cur->img.size() : 0;
                if (wp == VK_LEFT && n > 1) a.help_zoom = (a.help_zoom + n - 1) % n;
                else if (wp == VK_RIGHT && n > 1) a.help_zoom = (a.help_zoom + 1) % n;
                else if ((wp == VK_ESCAPE || wp == VK_BACK || wp == 'Z' || wp == VK_RETURN || wp == 'F' || wp == VK_SPACE) && once) a.help_zoom = -1;
                invalidate(a);
                return 0;
            }
            switch (wp) {
                case VK_ESCAPE: case VK_BACK: if (once) help_back(a); break;
                case VK_UP: case VK_DOWN: {
                    const int dir = wp == VK_UP ? 2 : 3;
                    if (!help_arrow(a, dir)) {
                        if (a.help_focus < 0 && a.help_level < 2 && !a.help_t.empty()) { a.help_want = "*"; invalidate(a); }   // the first card has the keys
                        else scroll(wp == VK_UP ? -60.f : 60.f);
                    }
                    break;
                }
                case VK_LEFT: case VK_RIGHT: {
                    const int dir = wp == VK_LEFT ? 0 : 1;
                    if (!help_arrow(a, dir)) {
                        if (a.help_focus < 0 && a.help_level < 2 && !a.help_t.empty()) { a.help_want = "*"; invalidate(a); }
                        else if (a.help_focus < 0 && a.help_level == 2 && once) help_step(a, (wp == VK_RIGHT) != rtl ? 1 : -1);   // a page nothing is focused on: Previous / Next
                    }
                    break;
                }
                case VK_PRIOR: scroll(-pg); break;
                case VK_NEXT: case VK_SPACE: scroll(pg); break;
                case VK_HOME: scroll(-1e6f); break;
                case VK_END: scroll(1e6f); break;
                case VK_TAB: help_tab(a, shift ? -1 : 1); break;
                case 'Q': if (once) { if (a.help_level == 2) help_step(a, -1); else step_page(a, -1); } break;
                case 'E': if (once) { if (a.help_level == 2) help_step(a, 1); else step_page(a, 1); } break;
                case VK_RETURN: case 'F': if (once) help_activate(a); break;
                case 'Z': if (cur && a.help_level == 2 && !cur->img.empty() && once) { a.help_zoom = 0; invalidate(a); } break;
                case 'P': if (once) help_pad_toggle(a); break;
                default: break;
            }
            return 0;
        }
        if ((a.page == 4 && !a.home_list && !a.home_news) || a.page == 1) {   // the red lines' buttons (Home, Installed): Tab goes there, then the arrows, Enter / F, Esc
            const int nl = 2 * (int)lost_idx(a).size();
            if (nl > 0) {
                const bool once = !(lp & (1 << 30)), shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                if (a.lost_focus >= nl) a.lost_focus = -1;
                if (wp == VK_TAB) {   // none -> first button -> ... -> last -> none
                    a.lost_focus = shift ? (a.lost_focus < 0 ? nl - 1 : a.lost_focus - 1) : (a.lost_focus + 1 >= nl ? -1 : a.lost_focus + 1);
                    invalidate(a);
                    return 0;
                }
                if (a.lost_focus >= 0) {
                    if (wp == VK_ESCAPE) { a.lost_focus = -1; invalidate(a); return 0; }
                    if (wp == VK_LEFT || wp == VK_RIGHT) { a.lost_focus ^= 1; invalidate(a); return 0; }
                    if (wp == VK_UP) { a.lost_focus = std::max(0, a.lost_focus - 2); invalidate(a); return 0; }
                    if (wp == VK_DOWN) { a.lost_focus = std::min(nl - 1, a.lost_focus + 2); invalidate(a); return 0; }
                    if (wp == VK_RETURN || wp == VK_SPACE || wp == 'F') { if (once) lost_run(a, a.lost_focus); return 0; }
                }
            }
        }
        // the game's keys: Q / E change the tab (they wrap), F confirms, Esc leaves
        switch (wp) {
            case 'Q': step_page(a, -1); return 0;
            case 'E': step_page(a, 1); return 0;
            case 'L': launch_game(a); return 0;
            case 'G': pick_game(a); return 0;
            case VK_ESCAPE:
                if (a.page == 1 && a.inst_grid) leave_grid(a);   // as in the game: out of the grid first
                else if (a.page == 4 && a.home_news) { a.home_news = false; invalidate(a); }
                else if (a.page == 4 && a.home_list) home_open_list(a, false);
                else if (a.page == 9 && a.hb_panel) hb_select(a, a.hb_sel);   // out of a colour's panel first
                else if (a.page != 4) go_back(a);
                else PostMessageW(h, WM_CLOSE, 0, 0);
                return 0;
            default: break;
        }
        if (a.page == 1 && wp == 'Z' && (GetKeyState(VK_CONTROL) & 0x8000)) { undo_removal(a); return 0; }   // Ctrl+Z
        if (a.page == 5) {
            switch (wp) {
                case VK_UP: a.more_sel = (a.more_sel + MORE_ROWS - 1) % MORE_ROWS; invalidate(a); break;
                case VK_DOWN: a.more_sel = (a.more_sel + 1) % MORE_ROWS; invalidate(a); break;
                case VK_RETURN: case 'F': if (!(lp & (1 << 30))) more_activate(a, a.more_sel); break;
                default: break;
            }
            return 0;
        }
        if (a.page == 9) {   // More > Hitbox Colours: Up / Down a row. In the list: Right / Enter / F go to the colour's panel. In the panel:
                             // Left / Right change the gauge (one step; held: faster), Enter / F on Reset, Backspace back to the list.
                             // R puts the kind back to its default, Del all of them (asked)
            const bool once = !(lp & (1 << 30));
            switch (wp) {
                case VK_UP:
                    if (a.hb_panel) hb_focus(a, (a.hb_row + HB_ROWS - 1) % HB_ROWS);
                    else hb_select(a, (a.hb_sel + bc::kCount - 1) % bc::kCount);
                    break;
                case VK_DOWN:
                    if (a.hb_panel) hb_focus(a, (a.hb_row + 1) % HB_ROWS);
                    else hb_select(a, (a.hb_sel + 1) % bc::kCount);
                    break;
                case VK_LEFT: case VK_RIGHT:
                    // one step, written at once; held: faster, written when the key is let go (WM_KEYUP)
                    if (a.hb_panel && a.hb_row < HB_RESET)
                        hb_step(a, a.hb_row, (wp == VK_LEFT ? -1 : 1) * (once || a.hb_row == HB_LINE ? 1 : a.hb_row == HB_HUE ? 5 : 2), once);
                    else if (!a.hb_panel && wp == VK_RIGHT && once) hb_focus(a, HB_HUE);
                    break;
                case VK_RETURN: case 'F':
                    if (!once) break;
                    if (!a.hb_panel) hb_focus(a, HB_HUE);
                    else if (a.hb_row == HB_RESET) hb_reset(a, hb_kind(a));
                    break;
                case VK_BACK: if (a.hb_panel) hb_select(a, a.hb_sel); break;
                case 'R': if (once) hb_reset(a, hb_kind(a)); break;
                case VK_DELETE: if (once) hb_reset_all(a); break;
                default: break;
            }
            return 0;
        }
        if (a.page == 8) {   // More > Uninstall: Up / Down a row, Space / Enter tick its box (Enter on the action row starts), F starts;
                             // then the panel's button
            const bool once = !(lp & (1 << 30));
            if (a.un_stage > 0) {
                if ((wp == VK_RETURN || wp == 'F' || wp == VK_SPACE) && once && a.un_stage >= 2) uninstall_next(a);
                return 0;
            }
            switch (wp) {
                case VK_UP: a.un_sel = (a.un_sel + UN_ROWS - 1) % UN_ROWS; a.sel_t0 = now_s(); invalidate(a); break;
                case VK_DOWN: a.un_sel = (a.un_sel + 1) % UN_ROWS; a.sel_t0 = now_s(); invalidate(a); break;
                case VK_SPACE: case VK_RETURN:
                    if (once && a.un_sel == UN_GO) uninstall_start(a);
                    else if (once) un_toggle(a, a.un_sel);
                    break;
                case 'F': if (once) uninstall_start(a); break;
                default: break;
            }
            return 0;
        }
        if (is_music(a)) {
            const float most = std::max(0.f, a.panel_h - a.panel_view), step = std::max(60.f, a.panel_view - 60.f);
            const bool on_track = music_track_at(a) != nullptr;
            const bool once = !(lp & (1 << 30));   // not again while the key is held
            switch (wp) {
                case VK_UP: if (a.inst_grid) move_cell(a, 0, -1); else select_category(a, a.cat - 1); break;
                case VK_DOWN: if (a.inst_grid) move_cell(a, 0, 1); else select_category(a, a.cat + 1); break;
                case VK_LEFT: if (a.inst_grid && on_track) music_shift(a, a.inst_sel, -1); else if (a.inst_grid) leave_grid(a); break;
                case VK_RIGHT: if (a.inst_grid && on_track) music_shift(a, a.inst_sel, 1); else if (!a.inst_grid) enter_grid(a); break;
                case VK_RETURN: case 'F': open_category(a); break;
                case 'N': if (once) music_action(a, A_NEW_SERIES); break;
                case 'R': if (once) music_action(a, A_RENAME); break;
                case 'I': if (once) music_action(a, A_IMAGE); break;
                case 'B': if (once && a.inst_grid) music_action(a, A_ADD_TRACKS); break;
                case VK_DELETE: case VK_BACK: if (once && a.inst_grid) music_action(a, A_DEL_SERIES); break;
                case VK_PRIOR: a.panel_scroll = std::max(0.f, a.panel_scroll - step); invalidate(a); break;
                case VK_NEXT: a.panel_scroll = std::min(most, a.panel_scroll + step); invalidate(a); break;
                case VK_HOME: a.panel_scroll = 0; invalidate(a); break;
                case VK_END: a.panel_scroll = most; invalidate(a); break;
                default: break;
            }
            return 0;
        }
        if (a.page == 1) {
            const float most = std::max(0.f, a.panel_h - a.panel_view), step = std::max(60.f, a.panel_view - 60.f);
            switch (wp) {
                case VK_UP: if (a.inst_grid) move_cell(a, 0, -1); else select_category(a, a.cat - 1); break;
                case VK_DOWN: if (a.inst_grid) move_cell(a, 0, 1); else select_category(a, a.cat + 1); break;
                case VK_LEFT: if (a.inst_grid) move_cell(a, -1, 0); break;
                case VK_RIGHT: if (a.inst_grid) move_cell(a, 1, 0); else enter_grid(a); break;
                case VK_RETURN: case 'F': open_category(a); break;
                case 'N': if (!(lp & (1 << 30))) move_nsfw_selected(a); break;   // not again while the key is held
                case 'H': if (!(lp & (1 << 30))) show_toggle(a, -1, -1); break;    // the outfit under the cursor: hidden / shown in the game
                case 'V': if (!(lp & (1 << 30))) hidden_only_toggle(a); break;     // the hidden outfits only, or all again
                case 'R': if (!(lp & (1 << 30))) fluffy_only_toggle(a); break;     // Fluffy's category: its mods replace only, On / Off
                case VK_DELETE: case VK_BACK: if (a.inst_grid && !(lp & (1 << 30))) remove_cells(a, removal_cells(a, -1)); break;
                case VK_SPACE: if (a.inst_grid && !(lp & (1 << 30))) inst_toggle_multi(a, a.inst_sel); break;
                case VK_PRIOR: a.panel_scroll = std::max(0.f, a.panel_scroll - step); invalidate(a); break;
                case VK_NEXT: a.panel_scroll = std::min(most, a.panel_scroll + step); invalidate(a); break;
                case VK_HOME: a.panel_scroll = 0; invalidate(a); break;
                case VK_END: a.panel_scroll = most; invalidate(a); break;
                default: break;
            }
            return 0;
        }
        if (a.page == 3) {
            switch (wp) {
                case VK_UP: a.crash_sel = (a.crash_sel + CR_ROWS - 1) % CR_ROWS; a.sel_t0 = now_s(); invalidate(a); break;
                case VK_DOWN: a.crash_sel = (a.crash_sel + 1) % CR_ROWS; a.sel_t0 = now_s(); invalidate(a); break;
                case VK_LEFT: case VK_RIGHT:
                    if (a.crash_sel == CR_DUMP && a.crash.has_dump && !a.crash_busy) { a.crash_dump = !a.crash_dump; invalidate(a); }
                    break;
                case VK_RETURN: if (!(lp & (1 << 30))) { if (a.crash_sel == CR_SEND) send_crash_report(a); else make_crash_report(a); } break;
                case 'F': if (!(lp & (1 << 30))) make_crash_report(a); break;   // not again while held
                case 'S': if (!(lp & (1 << 30))) send_crash_report(a); break;
                case 'O': if (!(lp & (1 << 30))) show_crash_zip(a); break;
                default: break;
            }
            return 0;
        }
        if (a.page == 4) {
            const bool once = !(lp & (1 << 30));   // not again while the key is held
            if (a.home_list) {
                switch (wp) {
                    case VK_UP: home_select(a, a.home_sel - 1); break;
                    case VK_DOWN: home_select(a, a.home_sel + 1); break;
                    case VK_HOME: home_select(a, 0); break;
                    case VK_END: home_select(a, (int)home_rows(a).size() - 1); break;
                    case VK_LEFT: case VK_RIGHT: case VK_SPACE: if (once) home_toggle(a, a.home_sel, false); break;
                    case VK_RETURN: if (once) home_toggle(a, a.home_sel, true); break;   // a row: its choice; the INSTALL row: the install
                    case 'F': if (once) home_install(a, true); break;
                    case VK_BACK: case 'C': if (once) home_open_list(a, false); break;
                    default: break;
                }
            } else {
                switch (wp) {
                    case VK_RETURN: case 'F': if (once) home_main(a); break;
                    case 'S': if (once && a.home_done) set_startup(a, !a.startup_on); break;
                    case 'C': if (once) home_open_list(a, true); break;
                    default: break;
                }
            }
            return 0;
        }
        if (a.page == 2) {
            switch (wp) {
                case VK_UP: select_option(a, (a.opt_sel + opt_rows() - 1) % opt_rows()); break;   // the rows wrap
                case VK_DOWN: select_option(a, (a.opt_sel + 1) % opt_rows()); break;
                case VK_LEFT: if (a.opt_sel == 0) change_language(a, -1); else if (a.opt_sel == OPT_STARTUP && !(lp & (1 << 30))) set_startup(a, !a.startup_on); else if (a.opt_sel == OPT_KEEPPAK && !(lp & (1 << 30))) { a.keep_pak = !a.keep_pak; keep_pak_set(a.keep_pak); invalidate(a); } else if ((a.opt_sel == OPT_SUITE || a.opt_sel == OPT_SELF) && !(lp & (1 << 30))) { toggle_auto(a, a.opt_sel); invalidate(a); } break;
                case VK_RIGHT: if (a.opt_sel == 0) change_language(a, 1); else if (a.opt_sel == OPT_STARTUP && !(lp & (1 << 30))) set_startup(a, !a.startup_on); else if (a.opt_sel == OPT_KEEPPAK && !(lp & (1 << 30))) { a.keep_pak = !a.keep_pak; keep_pak_set(a.keep_pak); invalidate(a); } else if ((a.opt_sel == OPT_SUITE || a.opt_sel == OPT_SELF) && !(lp & (1 << 30))) { toggle_auto(a, a.opt_sel); invalidate(a); } break;
                case VK_RETURN: case 'F': if (a.opt_sel != OPT_LANG && !(lp & (1 << 30))) update_action(a); break;   // not again while held
                case 'O': if (a.opt_sel == OPT_SUITE && !(lp & (1 << 30))) show_zip(a); break;
                default: break;
            }
            return 0;
        }
        switch (wp) {
            case VK_UP: move_sel(a, -1); break;
            case VK_DOWN: move_sel(a, 1); break;
            case VK_LEFT: change_value(a, a.sel, -1); break;
            case VK_RIGHT: change_value(a, a.sel, 1); break;
            case VK_RETURN: case 'F':   // the selected mod's button, then on to the next one to install
                if (lp & (1 << 30)) break;
                if (a.items.empty()) { browse(a); break; }
                install_item(a, a.sel);
                for (int k = 1; k < (int)a.items.size(); ++k) {
                    const int j = (a.sel + k) % (int)a.items.size();
                    if (item_can_go(a.items[j]) && !a.items[j].exists) { select(a, j); ensure_visible(a); break; }
                }
                break;
            case VK_DELETE: case VK_BACK: if (!a.installing) remove_selected(a); break;
            case 'B': browse(a); break;
            case 'N':   // a new series, for the selected music track
                if (!(lp & (1 << 30)) && a.sel < (int)a.items.size() && !a.items[a.sel].reading &&
                    a.items[a.sel].c.music == Classification::Track && a.items[a.sel].done != Item::Installed)
                    begin_edit(a, 1, L"");
                break;
            case VK_HOME: select(a, 0); ensure_visible(a); invalidate(a); break;
            case VK_END: select(a, (int)a.items.size() - 1); ensure_visible(a); invalidate(a); break;
            default: break;
        }
        return 0;
    case WM_DROPFILES: {
        HDROP d = reinterpret_cast<HDROP>(wp);
        const UINT n = DragQueryFileW(d, 0xFFFFFFFF, nullptr, 0);
        std::vector<std::wstring> paths;
        for (UINT i = 0; i < n; ++i) {
            const UINT len = DragQueryFileW(d, i, nullptr, 0);
            std::wstring p(len, L'\0');
            DragQueryFileW(d, i, &p[0], len + 1);
            paths.push_back(p);
        }
        DragFinish(d);
        if (a.crop.on) {   // a picture dropped on the crop tool: the one cropped now
            if (paths.size() == 1) crop_load(a, paths[0], nullptr);
            return 0;
        }
        drop_files(a, paths);   // the Home: placed at once, the result said there; any other page: the To install list
        return 0;
    }
    case MSG_GAME_GONE:   // the game's process ended: the Home's install waiting for it goes on
        game_gone(a);
        invalidate(a);
        return 0;
    case MSG_SENT: {
        std::unique_ptr<CrashSent> r(reinterpret_cast<CrashSent*>(lp));
        sent_done(a, *r);
        return 0;
    }
    case MSG_CRASH: {
        std::unique_ptr<CrashReport> r(reinterpret_cast<CrashReport*>(lp));
        crash_done(a, *r);
        a.crash = crash_look(a.game_dir);
        return 0;
    }
    case MSG_INIT: {
        std::unique_ptr<InitResult> r(reinterpret_cast<InitResult*>(lp));
        if (r->gen == a.gen) {
            a.loading = false;
            a.costume_ok = r->costume_ok;
            a.stage_ok = r->stage_ok;
            a.costume_note = r->costume_note;
            a.stage_note = r->stage_note;
        }
        invalidate(a);
        return 0;
    }
    case MSG_UPDATE: {
        std::unique_ptr<UpdateResult> r(reinterpret_cast<UpdateResult*>(lp));
        if (r->gen == a.gen) apply_update(a, *r);   // another game folder since: its own look-up is on the way
        if (a.self_restart) {                       // the sorter replaced itself: the new exe takes over
            a.self_restart = false;
            if (start_self()) { DestroyWindow(h); return 0; }
        }                                           // not started: the footer says to start it again
        invalidate(a);
        return 0;
    }
    case MSG_CLASSIFIED: {
        std::unique_ptr<ClassResult> r(reinterpret_cast<ClassResult*>(lp));
        if (r->gen != a.gen) return 0;
        if (Item* it = a.find(r->item)) {
            it->c = std::move(r->c);
            it->reading = false;
            it->nsfw = it->c.nsfw_guess;
            apply_series(*it);
            refresh_exists(a);
            drop_progress(a);
        }
        invalidate(a);
        return 0;
    }
    case MSG_PROGRESS:
        if (Item* it = a.find((int)wp)) { it->progress = (float)lp / 1000.f; invalidate(a); }
        return 0;
    case MSG_PICTURE: {
        std::unique_ptr<PicResult> r(reinterpret_cast<PicResult*>(lp));
        Pic& p = a.pics[r->key];
        release(p.bmp);
        p.state = r->ok ? Pic::Ready : Pic::None;
        p.w = r->pic.w;
        p.h = r->pic.h;
        p.px = std::move(r->pic.bgra);
        invalidate(a);
        return 0;
    }
    case MSG_PLACED: {
        std::unique_ptr<PlacedResult> r(reinterpret_cast<PlacedResult*>(lp));
        if (Item* it = a.find(r->item)) {
            it->done = r->r.state == PlaceResult::Installed ? Item::Installed : r->r.state == PlaceResult::Skipped ? Item::Skipped : Item::Failed;
            it->placed_to = r->r.dest.substr(0, r->r.dest.find_last_of(L'\\'));
            it->error = r->r.error;
            it->progress = -1.f;
        }
        if (++a.install_count >= a.install_total) {
            a.installing = false;
            a.install_done_note = true;
            char t[96];
            snprintf(t, sizeof t, "install: %d item(s) placed in %.0f ms", a.install_count, (step_clock() - a.install_t0) * 1000.0);
            step_log(t);
            // ---- pak_build.hpp: mods put in place, the paks built with them now ----
            bool placed = false;
            for (auto& i : a.items) placed = placed || i.done == Item::Installed;
            if (placed && a.hwnd && !a.game_dir.empty()) pak_build_request(a.hwnd, a.game_dir, "mods put in place");
        }
        refresh_exists(a);
        if (!a.installing && a.drop_pending) drop_finish(a);
        invalidate(a);
        return 0;
    }
    case WM_CLOSE:   // the X, Alt+F4: near the clock (the icon there quits); without the icon, as Quit
        if (a.dlg.open) { dlg_close(a); return 0; }   // a dialog open: the close answers it (No)
        if (a.tray) { hide_to_tray(a); return 0; }
        if (a.installing || a.up_busy == 2 || a.crash_busy || a.send_busy || a.un_busy) return 0;   // a copy, an update, a report or the uninstall is being made: the window stays
        DestroyWindow(h);
        return 0;
    case MSG_UNINSTALL: {   // uninstall.hpp
        std::unique_ptr<UninstallResult> r(reinterpret_cast<UninstallResult*>(lp));
        uninstall_done(a, *r);
        return 0;
    }
    case MSG_UNINSTALL_PROGRESS:   // where the uninstall's run is
        if (a.un_busy) { a.un_done = (int)wp; a.un_total = (int)lp; invalidate(a); }
        return 0;
    case MSG_PUSH: {   // update_push.hpp
        std::unique_ptr<std::string> v(reinterpret_cast<std::string*>(lp));
        if (wp == 1) suite_log(a.game_dir, *v);
        else on_pushed_version(a, *v);
        invalidate(a);
        return 0;
    }
    case MSG_TRAY:   // NOTIFYICON_VERSION_4: the event in LOWORD(lp), the cursor in wp
        switch (LOWORD(lp)) {
            case NIN_SELECT: case NIN_KEYSELECT: show_window(a); break;
            case WM_CONTEXTMENU: tray_menu(a, GET_X_LPARAM(wp), GET_Y_LPARAM(wp)); break;
            case NIN_BALLOONUSERCLICK:   // an update's notification: the page that installs it
                show_window(a);
                if (a.balloon == 1) set_page(a, 4);
                if (a.balloon == 2) { set_page(a, 2); select_option(a, OPT_SELF); }
                a.balloon = 0;
                break;
            default: break;
        }
        return 0;
    case WM_COPYDATA: {   // another copy started: this window in front, the files it was given added
        const COPYDATASTRUCT* cd = reinterpret_cast<const COPYDATASTRUCT*>(lp);
        if (!cd || cd->dwData != kPcForward || cd->cbData < sizeof(wchar_t)) return FALSE;
        std::wstring text(static_cast<const wchar_t*>(cd->lpData), cd->cbData / sizeof(wchar_t));
        while (!text.empty() && text.back() == L'\0') text.pop_back();
        std::vector<std::wstring> paths;
        for (size_t k = 0; k <= text.size();) {
            const size_t e = text.find(L'\n', k);
            const std::wstring part = text.substr(k, e == std::wstring::npos ? std::wstring::npos : e - k);
            if (k > 0 && !part.empty()) paths.push_back(part);   // the first part: the request ("show")
            if (e == std::wstring::npos) break;
            k = e + 1;
        }
        show_window(a);
        if (!paths.empty()) drop_files(a, paths);
        return TRUE;
    }
    case WM_DESTROY:
        finalize_removals(a);   // what is still waiting for its Undo goes to the Recycle Bin
        if (a.page == 9) hb_flush(a);
        a.push.stop();
        tray_remove(a);
        stop_game_watch(a);
        pak_build_stop();   // pak_build.hpp: a wait for the game ends; a build running finishes in its own process
        PostQuitMessage(0);
        return 0;
    }
    static const UINT taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
    if (m == taskbar_created && taskbar_created) { a.tray = false; tray_add(a); return 0; }   // Explorer started again: its icon too
    return DefWindowProcW(h, m, wp, lp);
}

// ---------------------------------------------------------------------------------------------
// --shot: the same drawing into a WIC bitmap, saved as a PNG; no window, no focus taken
// ---------------------------------------------------------------------------------------------

bool save_png(IWICImagingFactory* wic, IWICBitmap* bmp, const std::wstring& path) {
    IWICStream* st = nullptr;
    IWICBitmapEncoder* enc = nullptr;
    IWICBitmapFrameEncode* fr = nullptr;
    bool ok = SUCCEEDED(wic->CreateStream(&st)) && SUCCEEDED(st->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) &&
              SUCCEEDED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) &&
              SUCCEEDED(enc->Initialize(st, WICBitmapEncoderNoCache)) && SUCCEEDED(enc->CreateNewFrame(&fr, nullptr)) &&
              SUCCEEDED(fr->Initialize(nullptr));
    if (ok) {
        UINT w = 0, h = 0;
        bmp->GetSize(&w, &h);
        WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
        ok = SUCCEEDED(fr->SetSize(w, h)) && SUCCEEDED(fr->SetPixelFormat(&fmt)) && SUCCEEDED(fr->WriteSource(bmp, nullptr)) &&
             SUCCEEDED(fr->Commit()) && SUCCEEDED(enc->Commit());
    }
    release(fr);
    release(enc);
    release(st);
    return ok;
}

}  // namespace

// ---------------------------------------------------------------------------------------------
// Entry points
// ---------------------------------------------------------------------------------------------

// --page help (tests): the guide at a chapter's pages (--help-chapter <id>) or a page (--help-page <id>), its scroll, the buttons' names,
// the link the keys are on, a picture full size
void help_shot_setup(App& a, const UiOptions& o) {
    if (a.page != 6) return;
    help_sync(a);
    help_enter(a);
    if (o.help_ps >= 0) a.help_ps = o.help_ps == 1;
    if (!o.help_page.empty()) help_target(a, "#" + to_utf8(o.help_page));
    else if (!o.help_chapter.empty()) help_target(a, "#" + to_utf8(o.help_chapter));
    if (o.help_focus >= 0) { a.help_focus = o.help_focus; a.help_want.clear(); }   // --help-focus N: the N-th target has the keys
    a.help_zoom = o.help_zoom;
    a.help_reveal = o.help_focus >= 0;
}

int run_shot(const UiOptions& o) {
    App& a = g_app;
    if (!o.hint_layout.empty()) keylabel::set_test_layout(o.hint_layout);   // --hint-layout: the key hints as that layout shows them
    a.opt = o;
    a.W = o.width;
    a.H = o.height;
    a.game_dir = o.game_dir;
    a.shot_ctx.game_dir = o.game_dir;
    a.shot_ctx.work_dir = o.work_dir;
    classify_init(a.shot_ctx);
    a.costume_ok = a.shot_ctx.costume_ok;
    a.stage_ok = a.shot_ctx.stage_ok;
    a.costume_note = a.shot_ctx.costume_note;
    a.stage_note = a.shot_ctx.stage_note;
    a.startup_on = pc_startup_on();   // read only (tests: SF6_OVERDRIVE_PROFILE)
    a.keep_pak = keep_pak_enabled();
    for (auto& p : o.items) {
        Item it;
        it.id = a.next_id++;
        it.path = p;
        it.c = classify(p, a.shot_ctx, ++a.seq);
        it.reading = false;
        it.nsfw = it.c.nsfw_guess;
        a.items.push_back(std::move(it));
    }
    for (int n : o.nsfw_yes) if (n >= 0 && n < (int)a.items.size()) a.items[n].nsfw = true;
    for (int n : o.replace) if (n >= 0 && n < (int)a.items.size()) a.items[n].replace = true;
    for (size_t k = 0; k + 1 < o.series.size(); k += 2) {
        const int n = _wtoi(o.series[k].c_str());
        if (n >= 0 && n < (int)a.items.size()) { a.items[n].series = o.series[k + 1]; apply_series(a.items[n]); }
    }
    refresh_exists(a);
    if (o.install || o.drop_demo) {
        for (auto& it : a.items) {
            if (it.c.cat == Category::Unknown) continue;
            const PlaceResult r = place_item(a.game_dir, it.c, it.nsfw, it.exists && it.replace);
            it.done = r.state == PlaceResult::Installed ? Item::Installed : r.state == PlaceResult::Skipped ? Item::Skipped : Item::Failed;
            it.placed_to = r.dest.substr(0, r.dest.find_last_of(L'\\'));
            it.error = r.error;
        }
        a.install_done_note = true;
        refresh_exists(a);
        if (o.drop_demo) drop_finish(a);   // --drop-demo: files dropped on the Home, placed, the result said there
    }
    if (o.select >= 0 && !a.items.empty()) {
        a.sel = std::min(o.select, (int)a.items.size() - 1);
    }
    a.page = o.page >= 0 && o.page < kPages ? o.page : o.items.empty() || o.drop_demo ? 4 : 0;
    help_shot_setup(a, o);
    if (o.tour >= 0) { a.tour = std::min(o.tour, kTourSteps - 1); a.page = a.tour == 1 ? 0 : a.tour == 2 ? 1 : 4; }
    a.cat = o.category;
    reload_reinstall(a);   // the Home's red lines
    if (a.page == 1) scan_installed(a);
    if (a.page == 2) a.kept_zip = has_kept_zip(a);
    if (a.page == 1 && o.select >= 0) { a.inst_grid = true; a.inst_sel = o.select; }
    check_game(a, true);
    if (!init_graphics()) return 3;
    if (a.page == 1 && !o.inst_demo.empty()) {
        // --inst-demo (tests, --shot): the Installed page's states, made for real on the test game folder: cursor:N, multi:N;N, hover:N,
        // removed:N;N (removed at once: the Undo bar shows), inuse:N (a file of that mod held open, then removed: refused),
        // out:R (the cursor on its card's outfit row R), hidden:1 (V: the hidden outfits only), toggle:C;R (that outfit row clicked:
        // costume_slots.ini written for real, the test folder's)
        std::vector<std::wstring> toks;
        for (size_t k = 0; k <= o.inst_demo.size();) {
            const size_t e = o.inst_demo.find(L',', k);
            toks.push_back(o.inst_demo.substr(k, e == std::wstring::npos ? std::wstring::npos : e - k));
            if (e == std::wstring::npos) break;
            k = e + 1;
        }
        auto nums = [](const std::wstring& t) {
            std::vector<int> v;
            const size_t c = t.find(L':');
            for (size_t k = c + 1; c != std::wstring::npos && k <= t.size();) {
                const size_t e = t.find(L';', k);
                v.push_back(_wtoi(t.substr(k, e == std::wstring::npos ? std::wstring::npos : e - k).c_str()));
                if (e == std::wstring::npos) break;
                k = e + 1;
            }
            return v;
        };
        for (auto& t : toks) {
            const std::vector<int> n = nums(t);
            if (n.empty()) continue;
            if (t.rfind(L"cursor", 0) == 0) { a.inst_grid = true; a.inst_sel = n[0]; }
            else if (t.rfind(L"out", 0) == 0) { a.out_cell = a.inst_sel; a.out_row = n[0]; }   // out:R: the cursor on its card's outfit row R
            else if (t.rfind(L"hidden", 0) == 0) { if (n[0] && !a.hidden_only) hidden_only_toggle(a); }   // hidden:1: V pressed
            else if (t.rfind(L"fluffy", 0) == 0) { if (n[0]) fluffy_only_toggle(a); }   // fluffy:1: R pressed (written for real)
            else if (t.rfind(L"toggle", 0) == 0) show_toggle(a, n[0], n.size() > 1 ? n[1] : -1);   // toggle:C;R: a click on that outfit row (written for real)
            else if (t.rfind(L"multi", 0) == 0) {
                const Grid g = grid_layout(a);
                for (int i : n) if (i >= 0 && i < item_count(a, g) && !item_path(a, g, i).empty()) a.inst_multi.push_back(item_path(a, g, i));
                if (!n.empty()) { a.inst_grid = true; a.inst_sel = n[0]; }
            } else if (t.rfind(L"removed", 0) == 0) remove_cells(a, n);
            else if (t.rfind(L"inuse", 0) == 0) {
                const Grid g = grid_layout(a);
                if (n[0] >= 0 && n[0] < item_count(a, g)) {
                    std::wstring p = item_path(a, g, n[0]);
                    std::vector<std::wstring> dirs{p};
                    std::wstring file;
                    if (!dir_exists_w(p)) file = p;
                    while (file.empty() && !dirs.empty()) {   // the first file inside the folder
                        const std::wstring d = dirs.back();
                        dirs.pop_back();
                        WIN32_FIND_DATAW fd;
                        HANDLE f = FindFirstFileW(long_path_w(d + L"\\*").c_str(), &fd);
                        if (f == INVALID_HANDLE_VALUE) continue;
                        do {
                            if (fd.cFileName[0] == L'.') continue;
                            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) dirs.push_back(d + L"\\" + fd.cFileName);
                            else if (file.empty()) file = d + L"\\" + fd.cFileName;
                        } while (FindNextFileW(f, &fd));
                        FindClose(f);
                    }
                    if (!file.empty()) CreateFileW(long_path_w(file).c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);   // kept open until the process ends
                    remove_cells(a, {n[0]});
                }
            } else if (t.rfind(L"menu", 0) == 0) {   // menu:N[;row lit] / menuedge:N (opened near the window's bottom right)
                const Grid g = grid_layout(a);
                const InstPanel ip = inst_panel(a);
                if (n[0] >= 0 && n[0] < item_count(a, g)) {
                    const D2D1_RECT_F r = item_rect(a, g, n[0]);
                    float mx = (r.left + r.right) / 2, my = ip.y0 - a.panel_scroll + r.top + (r.bottom - r.top) * 0.35f;
                    if (t.rfind(L"menuedge", 0) == 0) { mx = a.W - 40.f; my = a.H - 90.f; }
                    ctx_open(a, n[0], mx, my);
                    a.ctx.t0 = now_s() - 10;
                    if (n.size() > 1) a.ctx.sel = n[1];
                    a.mouse = {LONG(mx), LONG(my)};
                }
            } else if (t.rfind(L"hover", 0) == 0) {
                const Grid g = grid_layout(a);
                const InstPanel ip = inst_panel(a);
                if (n[0] >= 0 && n[0] < item_count(a, g)) {
                    const D2D1_RECT_F r = item_rect(a, g, n[0]);
                    a.mouse = {LONG((r.left + r.right) / 2), LONG(ip.y0 - a.panel_scroll + r.top + (r.bottom - r.top) * 0.35f)};
                }
            }
        }
    }
    for (int k = 0; k < std::abs(o.lang_step); ++k) change_language(a, o.lang_step < 0 ? -1 : 1);
    // --update: the updates row's states, in line (--select 1 on the Options page puts the cursor on it)
    if (a.page == 2 && o.select >= 0) a.opt_sel = std::min(o.select, opt_rows() - 1);
    if (a.page == 3 && o.select >= 0) a.crash_sel = std::min(o.select, CR_ROWS - 1);
    if (a.page == 5 && o.select >= 0) a.more_sel = std::min(o.select, MORE_ROWS - 1);
    if (a.page == 9) {   // More > Hitbox Colours: --select N its kind, --hb-row N the keys in its panel
        hb_enter(a);
        if (o.select >= 0) hb_select(a, o.select);
        if (o.hb_row >= HB_ROWS) { hb_reset_all(a); a.dlg.t0 = now_s() - 1.0; }   // the Reset All question, past its fade-in
        else if (o.hb_row >= 0) hb_focus(a, o.hb_row);
    }
    if (o.update == 1 || o.update >= 3) a.up_check = suite_check(a.game_dir, false, o.manifest, &a.self_check);
    if (o.update == 2) a.up_busy = 1;
    if (o.update == 3 || o.update == 5 || o.update == 6) { a.up_busy = 2; a.up_home = a.page == 4 && o.update != 6; }
    // the Home's choice (--choose ids: those on, the others left out) and its list (--home choose, --select N its row)
    if (!o.choose.empty() && o.choose != L"all") {
        const std::string l = "," + to_utf8(o.choose) + ",";
        for (auto& p : a.up_check.packages) a.home_on[p.id] = l.find("," + p.id + ",") != std::string::npos;
    }
    if (o.home_news && a.page == 4) a.home_news = !a.up_check.lines.empty();
    if (o.more_msg && a.page == 5) { a.more_msg = Msg{o.more_msg == 1 ? T_CHECK_UPTODATE : T_HOME_FAILED, {}}; a.more_err = o.more_msg == 2; }
    if (o.wait_game && a.page == 4) { a.home_wait = true; a.game_running = true; }
    if (o.update == 5 || o.update == 6) {   // 42 % of the download: the suite's, the sorter's own
        a.up_self = o.update == 6;
        a.up_progress.total.store(1000);
        a.up_progress.done.store(420);
        a.up_progress.step.store(sf6up::Progress::Download);
    }
    if (o.update == 4) {   // the install, in line (test folders only), as the Home's button or the Options row asks it
        UpdateResult r;
        r.kind = 1;
        const bool choice = a.page == 4 && (o.home_list || a.up_check.state != SuiteCheck::Available);
        const std::vector<std::string> chosen = home_chosen(a);
        a.up_home = a.page == 4;
        r.inst = suite_install(a.game_dir, a.up_check, language(), a.game_running, nullptr, choice ? &chosen : nullptr, o.assets);
        apply_update(a, r);
        a.up_check = suite_check(a.game_dir, false, o.manifest, &a.self_check);   // what the folder holds now (the window looks again)
        classify_init(a.shot_ctx);
        a.costume_ok = a.shot_ctx.costume_ok;
        a.stage_ok = a.shot_ctx.stage_ok;
        a.costume_note = a.shot_ctx.costume_note;
        a.stage_note = a.shot_ctx.stage_note;
    } else if (o.home_list && a.page == 4) {
        a.home_list = !a.up_check.packages.empty();
        if (o.select >= 0) a.home_sel = std::min(o.select, (int)home_rows(a).size() - 1);
    }
    if (a.page == 8) {   // More > Uninstall: --uninstall-rows (ticked), --select N, then --uninstall-step N or --uninstall-panel
        un_enter(a);
        if (!o.un_rows.empty()) {
            const std::wstring l = L"," + o.un_rows + L",";
            const wchar_t* const names[UN_TICKS] = { L"suite", L"manager", L"mods", L"everything" };
            for (int k = 0; k < UN_TICKS; ++k) a.un_tick[k] = l.find(std::wstring(L",") + names[k] + L",") != std::wstring::npos;
            if (l.find(L",everything,") != std::wstring::npos) { a.un_tick[UN_ALL] = false; un_toggle(a, UN_ALL); }
            if (l.find(L",steam-off,") != std::wstring::npos) a.un_verify = false;
            if (l.find(L",steam-on,") != std::wstring::npos) a.un_verify = true;
        }
        if (o.select >= 0) a.un_sel = std::min(o.select, UN_ROWS - 1);
        if (o.un_step > 0) {   // the questions: the first one, its first button pressed N - 1 times (never the run)
            uninstall_start(a);
            for (int i = 1; i < o.un_step && a.dlg.open; ++i) dlg_press(a, 0);
            a.dlg.t0 = now_s() - 1.0;   // past its fade-in
        }
        if (o.un_panel == 1) {   // the run on its way: as at 37 items of 120
            a.un_stage = 1;
            a.un_busy = true;
            a.un_done = 37;
            a.un_total = 120;
        } else if (o.un_panel >= 2 && _wgetenv(L"SF6_MANAGER_FAKE_BIN") && _wgetenv(L"SF6_MANAGER_FAKE_STEAM")) {
            // what it did, Steam's check, the Manager's removal: the run made in line on a test folder (the Recycle Bin and Steam
            // stood in for: never without both), then Next pressed up to that panel (the Manager is never removed here)
            UninstallChoice ch;
            ch.suite = a.un_tick[UN_SUITE];
            ch.mods = a.un_tick[UN_MODS];
            ch.data = a.un_tick[UN_ALL] && a.un_scan.data;
            ch.remove_ref = o.un_ref;
            ch.hollow_ok = true;
            a.un_manager = a.un_tick[UN_MANAGER];
            a.un_ran = true;
            UninstallResult r = uninstall_run(a.game_dir, ch, 0, nullptr, nullptr);
            a.un_busy = true;
            uninstall_done(a, r);
            while (a.un_stage < o.un_panel && a.un_stage < 4 && uninstall_button(a) == T_B_NEXT) uninstall_next(a);
        }
    }
    // the Home's install: the REFramework question (--ref-question, a dinput8.dll there that is not the release's; --assets)
    if (a.page == 4 && o.ref_question) {
        const RefCompare c = suite_reframework_compare(a.game_dir, a.up_check, o.assets);
        if (c.state == RefCompare::Differs) { ref_ask_dialog(a, c); a.dlg.t0 = now_s() - 1.0; }
    }
    PictureLoader loader(o.work_dir, pictures_cache_dir());
    a.shot_loader = &loader;
    IWICImagingFactory* wic = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) return 3;
    IWICBitmap* bmp = nullptr;
    wic->CreateBitmap(UINT(a.W), UINT(a.H), GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bmp);
    ID2D1RenderTarget* rt = nullptr;
    D2D1_RENDER_TARGET_PROPERTIES p = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
                                                                   D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.f, 96.f);
    if (!bmp || FAILED(g_d2d->CreateWicBitmapRenderTarget(bmp, p, &rt))) { release(bmp); release(wic); return 3; }
    a.sel_t0 = now_s() - o.marquee;   // --marquee S: as S seconds after the cursor came (a long name scrolled)
    // twice: the first pass lays the list out (its height, the hit list); the selected row is then scrolled into view, as on screen
    if (a.page == 3 || a.page == 5) { a.crash = crash_look(a.game_dir); a.crash_signed = crash_signin(a.game_dir).ok; }
    if (!o.crop.empty() && a.page == 1) open_crop(a, o.crop);
    if (!o.edit.empty()) { begin_edit(a, 1, L""); a.edit_text = o.edit; }
    render(a, rt);
    if (a.page == 6) a.help_scroll = o.help_scroll;   // the first pass measured the page: the scroll asked for fits now
    ensure_visible(a);
    if (is_music(a) && a.inst_grid) {
        a.inst_sel = std::max(0, std::min(a.inst_sel, (int)music_rows(a).size() - 1));
        ensure_music_visible(a);
    } else if (a.page == 1 && a.inst_grid) {
        const Grid g = grid_layout(a);
        a.inst_sel = std::max(0, std::min(a.inst_sel, (int)g.cells.size() - 1));
        a.inst_grid = !g.cells.empty();
        ensure_cell_visible(a, g);
        if (o.move) move_nsfw_selected(a);   // --move: N on that picture (the tests' folders only), then the page it leaves
    }
    render(a, rt);
    if (a.page == 6 && o.help_wait > 0.f) {   // --help-wait S: the guide's pictures come from the site; the shot is taken when they are all there
        const double w0 = now_s();
        while (a.animating && now_s() - w0 < o.help_wait) { Sleep(120); render(a, rt); }
    }
    const bool ok = save_png(wic, bmp, o.shot);
    drop_pictures(a, true);
    a.shot_loader = nullptr;
    release(rt);
    release(bmp);
    release(wic);
    return ok ? 0 : 4;
}

int run_window(const UiOptions& o) {
    App& a = g_app;
    if (!o.hint_layout.empty()) keylabel::set_test_layout(o.hint_layout);
    a.opt = o;
    self_cleanup();   // the exe a self-update replaced, kept as <exe>.old until then
    if (!init_graphics()) return 3;
    Worker worker;
    worker.work_dir = o.work_dir;
    a.worker = &worker;

    WNDCLASSEXW wc{sizeof wc};
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.hIcon = app_icon(SM_CXICON, GetDpiForSystem());     // the Manager's (res\manager.rc), then at the window's own DPI
    wc.hIconSm = app_icon(SM_CXSMICON, GetDpiForSystem());
    wc.lpszClassName = pc_window_class();   // the next copy started finds this window (one instance: this_pc.hpp)
    RegisterClassExW(&wc);
    const std::wstring title = T(T_TITLE);
    a.hwnd = CreateWindowExW(WS_EX_APPWINDOW | WS_EX_ACCEPTFILES, wc.lpszClassName, title.c_str(),
                             WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 800, 600, nullptr, nullptr, wc.hInstance, nullptr);
    if (!a.hwnd) return 2;
    set_window_icons(a);
    worker.target = a.hwnd;
    worker.start();
    PicThread pictures;
    pictures.target = a.hwnd;
    pictures.work_dir = o.work_dir;
    pictures.cache_dir = pictures_cache_dir();
    pictures.start();
    a.pic_thread = &pictures;
    UpdateThread updates;
    updates.start(a.hwnd);
    a.updater = &updates;
    a.push.start(a.hwnd, MSG_PUSH);   // the server's word that a release is out (update_push.hpp)
    {
        const float s = dip_scale(a.hwnd);
        const int w = int(o.width * s), hgt = int(o.height * s);
        HMONITOR mon = MonitorFromWindow(a.hwnd, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(mon, &mi);
        const RECT& wa = mi.rcWork;
        const int ww = std::min(w, int(wa.right - wa.left)), hh = std::min(hgt, int(wa.bottom - wa.top));
        SetWindowPos(a.hwnd, nullptr, wa.left + (wa.right - wa.left - ww) / 2, wa.top + (wa.bottom - wa.top - hh) / 2, ww, hh,
                     SWP_NOZORDER | SWP_FRAMECHANGED);
        BOOL dark = TRUE;
        DwmSetWindowAttribute(a.hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof dark);
        COLORREF border = RGB(0x2A, 0x31, 0x4E);
        DwmSetWindowAttribute(a.hwnd, 34 /* DWMWA_BORDER_COLOR */, &border, sizeof border);
        int corner = 1;   // DWMWCP_DONOTROUND: square, like the game's frames
        DwmSetWindowAttribute(a.hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corner, sizeof corner);
    }
    set_game_dir(a, o.game_dir);
    if (!o.items.empty()) add_paths(a, o.items);
    a.cat = o.category;
    set_page(a, o.page >= 0 && o.page < kPages ? o.page : o.items.empty() ? 4 : 0);   // the Home, unless files were given
    help_shot_setup(a, o);
    // tests: the cursor on a row, a series' track, the crop tool, a name being typed (the screenshots of the window)
    if (a.page == 2 && o.select >= 0) a.opt_sel = std::min(o.select, opt_rows() - 1);
    if (a.page == 3 && o.select >= 0) a.crash_sel = std::min(o.select, CR_ROWS - 1);
    if (a.page == 5 && o.select >= 0) a.more_sel = std::min(o.select, MORE_ROWS - 1);
    if (a.page == 9) {   // More > Hitbox Colours: --select N its kind, --hb-row N the keys in its panel
        hb_enter(a);
        if (o.select >= 0) hb_select(a, o.select);
        if (o.hb_row >= HB_ROWS) { hb_reset_all(a); a.dlg.t0 = now_s() - 1.0; }   // the Reset All question, past its fade-in
        else if (o.hb_row >= 0) hb_focus(a, o.hb_row);
    }
    if (a.page == 1 && o.select >= 0) {
        a.inst_grid = true;
        a.inst_sel = o.select;
        if (is_music(a)) { a.inst_sel = std::max(0, std::min(a.inst_sel, (int)music_rows(a).size() - 1)); ensure_music_visible(a); }
    }
    for (size_t k = 0; k + 1 < o.series.size(); k += 2) {
        const int n = _wtoi(o.series[k].c_str());
        if (n >= 0 && n < (int)a.items.size()) a.items[n].series = o.series[k + 1];
    }
    if (o.select >= 0 && a.page == 0 && !a.items.empty()) select(a, o.select);
    if (!o.crop.empty() && a.page == 1) open_crop(a, o.crop);
    if (!o.edit.empty()) { begin_edit(a, 1, L""); a.edit_text = o.edit; }
    if (!o.report_out.empty() && a.page == 3) make_crash_report(a);
    if (o.tour >= 0) tour_show(a, o.tour);
    else if (o.first_run && o.items.empty()) tour_show(a, 0);
    check_game(a, true);
    a.keep_pak = keep_pak_enabled();
    a.startup_on = pc_startup_on();
    tray_add(a);
    SetTimer(a.hwnd, 6, 6u * 3600u * 1000u, nullptr);   // the release looked up again every 6 hours
    if (o.tray && a.tray) SetTimer(a.hwnd, 1, 2000, nullptr);   // --tray (Start with Windows): only the icon near the clock
    else {
        ShowWindow(a.hwnd, SW_SHOWNORMAL);
        UpdateWindow(a.hwnd);
        SetTimer(a.hwnd, 1, 33, nullptr);
    }
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    worker.stop();
    a.worker = nullptr;
    pictures.stop();
    a.pic_thread = nullptr;
    updates.stop();
    a.updater = nullptr;
    drop_pictures(a, true);
    release(a.rt);
    release(a.dcrt);
    return 0;
}

int run_tray_test() {
    App& a = g_app;
    WNDCLASSEXW wc{sizeof wc};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hIcon = app_icon(SM_CXICON, GetDpiForSystem());
    wc.lpszClassName = L"SF6_OVERDRIVE_Manager_tray_test";
    RegisterClassExW(&wc);
    a.hwnd = CreateWindowExW(0, wc.lpszClassName, L"", WS_OVERLAPPED, 0, 0, 10, 10, nullptr, nullptr, wc.hInstance, nullptr);
    if (!a.hwnd) return 2;
    tray_add(a);
    const bool added = a.tray;
    NOTIFYICONDATAW n{sizeof n};
    n.hWnd = a.hwnd;
    n.uID = 1;
    const bool removed = added && Shell_NotifyIconW(NIM_DELETE, &n) != FALSE;
    a.tray = false;
    DestroyWindow(a.hwnd);
    a.hwnd = nullptr;
    return added && removed ? 0 : 1;
}
