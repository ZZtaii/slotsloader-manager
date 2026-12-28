// SF6 Slots -- Master Volume above the game's top. Design and rules: master_gain_logic.hpp.
//
// The sound-card stage: the game's audio engine (Wwise) writes into the sound card's shared-mode buffer through
// IAudioRenderClient::GetBuffer / ReleaseBuffer. All render clients of the process share one vtable (the system's own class), so
// patching two slots of it (a pointer swap in a data page, no code patched, no library) catches every one of them, the game's
// present clients included. IAudioClient::Initialize and GetService are patched the same way to learn each client's format and to
// leave exclusive-mode clients alone (never touched). A client whose format is not float32 / int16 / int24 / int32 PCM is left
// alone and logged once. A float32 buffer that is not plausible audio (NaN, far above full scale) disables the stage for that client.
//
// Until the level goes above 10 nothing is touched: the buffers are the game's, bit for bit. After that, the stage of a client
// stays engaged (its constant 2 ms delay: master_gain_logic.hpp).
//
// The Drive Impact Sonar (di_sonar.cpp) adds its pings here, into one client only: while the sonar's row is On (disonar::render_on)
// each usable client's non-silent frames are counted per second and the one writing the most is the main output (pick_main; another
// one takes over only when it writes 25 % more, or when the main one stopped for 1.5 s). While a ping rings the main output's buffer
// is converted to float, the pings added, then the stage's gain runs as before (Master Volume above 10 applies to them too) and the
// buffer is converted back. No ping ringing: nothing of this touches the buffers. The render threads never wait on the game thread
// (atomics and the sonar's lock-free queue).
#include "slots.hpp"
#include "slots_ui.hpp"
#include "master_gain.hpp"
#include "master_gain_logic.hpp"
#include "di_sonar.hpp"

#include <audioclient.h>
#include <mmdeviceapi.h>
#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>

namespace slots::mastergain {
namespace {

// KSDATAFORMAT_SUBTYPE_PCM / _IEEE_FLOAT (ksmedia.h), written out: no extra library
constexpr GUID kSubPcm = { 0x00000001, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 } };
constexpr GUID kSubFloat = { 0x00000003, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 } };

constexpr const char* kFile = "reframework/data/SF6_CostumeSlots_data/master_gain.json";

std::atomic<float> g_target{1.0f};         // the gain the render threads aim at
std::atomic<int> g_level{kGameMax};

// ---- per client ------------------------------------------------------------------------------------------------------------
struct Client {
    void* render = nullptr;      // the IAudioRenderClient
    void* audio = nullptr;       // its IAudioClient (when GetService was seen)
    Fmt fmt = Fmt::Unknown;
    uint32_t rate = 0, channels = 0, block = 0;
    bool exclusive = false, refused = false, logged = false;
    uint8_t* buf = nullptr;      // GetBuffer's last pointer
    UINT32 frames = 0;
    std::unique_ptr<Stage> stage;
    std::vector<float> tmp;
    // the DI sonar's pick of the main output (pick_main): this client's own render thread writes, any thread reads
    uint64_t win_ms = 0;         // its counting window: start, non-silent frames in it
    uint32_t win_frames = 0;
    std::atomic<uint32_t> fps{ 0 };          // non-silent frames per second, last window
    std::atomic<uint64_t> last_ms{ 0 };      // its last ReleaseBuffer (GetTickCount64)
};
constexpr int kMaxClients = 16;
Client g_clients[kMaxClients];
std::mutex g_clients_mu;             // taken to add / find a slot only (the render threads hold it for a few instructions)
std::atomic<int> g_main{ -1 };       // the DI sonar's main output: an index of g_clients, -1 none
std::atomic<int> g_main_serial{ 0 }; // +1 at each change of it (the game thread logs it)

struct AudioFmt { Fmt fmt = Fmt::Unknown; uint32_t rate = 0, channels = 0, block = 0; };
AudioFmt read_format(const WAVEFORMATEX* w) {
    AudioFmt a;
    if (!w) return a;
    a.rate = w->nSamplesPerSec; a.channels = w->nChannels; a.block = w->nBlockAlign;
    WORD tag = w->wFormatTag;
    WORD bits = w->wBitsPerSample;
    if (tag == WAVE_FORMAT_EXTENSIBLE && w->cbSize >= 22) {
        const auto* x = reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(w);
        if (x->SubFormat == kSubFloat) tag = WAVE_FORMAT_IEEE_FLOAT;
        else if (x->SubFormat == kSubPcm) tag = WAVE_FORMAT_PCM;
        else tag = 0;
    }
    if (tag == WAVE_FORMAT_IEEE_FLOAT && bits == 32) a.fmt = Fmt::F32;
    else if (tag == WAVE_FORMAT_PCM && bits == 16) a.fmt = Fmt::I16;
    else if (tag == WAVE_FORMAT_PCM && bits == 24 && w->nBlockAlign == 3 * w->nChannels) a.fmt = Fmt::I24;
    else if (tag == WAVE_FORMAT_PCM && bits == 32) a.fmt = Fmt::I32;
    if (a.channels == 0 || a.channels > 16 || a.block != static_cast<uint32_t>(bytes_of(a.fmt)) * a.channels) a.fmt = Fmt::Unknown;
    return a;
}

Client* find_render(void* render, bool create) {
    std::lock_guard<std::mutex> lk(g_clients_mu);
    for (auto& c : g_clients) if (c.render == render) return &c;
    if (!create) return nullptr;
    for (auto& c : g_clients) if (!c.render) { c.render = render; return &c; }
    return nullptr;
}

// ---- the patched slots -----------------------------------------------------------------------------------------------------
using GetBuffer_t = HRESULT(STDMETHODCALLTYPE*)(IAudioRenderClient*, UINT32, BYTE**);
using ReleaseBuffer_t = HRESULT(STDMETHODCALLTYPE*)(IAudioRenderClient*, UINT32, DWORD);
using Initialize_t = HRESULT(STDMETHODCALLTYPE*)(IAudioClient*, AUDCLNT_SHAREMODE, DWORD, REFERENCE_TIME, REFERENCE_TIME, const WAVEFORMATEX*, LPCGUID);
using GetService_t = HRESULT(STDMETHODCALLTYPE*)(IAudioClient*, REFIID, void**);
GetBuffer_t o_GetBuffer; ReleaseBuffer_t o_ReleaseBuffer; Initialize_t o_Initialize; GetService_t o_GetService;

// Per audio client: the format and mode of its Initialize (the audio client pointer = the key until GetService binds it)
struct Pending { void* audio = nullptr; AudioFmt f; bool exclusive = false; };
Pending g_pending[kMaxClients];
std::mutex g_pending_mu;
AudioFmt g_mix;                      // the device's mix format: the guess for a client whose Initialize ran before the patch

HRESULT STDMETHODCALLTYPE h_Initialize(IAudioClient* self, AUDCLNT_SHAREMODE mode, DWORD flags, REFERENCE_TIME a, REFERENCE_TIME b, const WAVEFORMATEX* fmt, LPCGUID g) {
    const HRESULT hr = o_Initialize(self, mode, flags, a, b, fmt, g);
    if (SUCCEEDED(hr)) {
        std::lock_guard<std::mutex> lk(g_pending_mu);
        Pending* slot = nullptr;
        for (auto& p : g_pending) if (p.audio == self) { slot = &p; break; }
        if (!slot) for (auto& p : g_pending) if (!p.audio) { slot = &p; break; }
        if (slot) { slot->audio = self; slot->f = read_format(fmt); slot->exclusive = mode == AUDCLNT_SHAREMODE_EXCLUSIVE; }
    }
    return hr;
}
HRESULT STDMETHODCALLTYPE h_GetService(IAudioClient* self, REFIID riid, void** out) {
    const HRESULT hr = o_GetService(self, riid, out);
    if (SUCCEEDED(hr) && out && *out && riid == __uuidof(IAudioRenderClient)) {
        Pending p;
        { std::lock_guard<std::mutex> lk(g_pending_mu); for (auto& q : g_pending) if (q.audio == self) { p = q; break; } }
        if (Client* c = find_render(*out, true)) {
            c->audio = self;
            c->exclusive = p.audio ? p.exclusive : false;
            const AudioFmt f = p.audio ? p.f : g_mix;
            c->fmt = f.fmt; c->rate = f.rate; c->channels = f.channels; c->block = f.block;
            c->refused = c->exclusive || f.fmt == Fmt::Unknown;
            if (!c->logged) {
                c->logged = true;
                logf("master gain: render client %p: %s, %u Hz, %u channel(s), format %d%s", *out, c->exclusive ? "exclusive (left alone)" : "shared", c->rate, c->channels,
                     static_cast<int>(c->fmt), c->refused ? " -- left alone" : "");
            }
        }
    }
    return hr;
}
Client* client_for(void* render) {
    Client* c = find_render(render, true);       // a client created before the patch: the mix format's guess
    if (c && !c->logged) {
        c->logged = true;
        c->fmt = g_mix.fmt; c->rate = g_mix.rate; c->channels = g_mix.channels; c->block = g_mix.block;
        c->refused = g_mix.fmt == Fmt::Unknown;
        logf("master gain: render client %p seen without its Initialize: the device's mix format (%u Hz, %u channel(s), format %d)%s", render, c->rate, c->channels,
             static_cast<int>(c->fmt), c->refused ? " -- left alone" : "");
    }
    return c;
}
HRESULT STDMETHODCALLTYPE h_GetBuffer(IAudioRenderClient* self, UINT32 frames, BYTE** data) {
    const HRESULT hr = o_GetBuffer(self, frames, data);
    if (SUCCEEDED(hr) && data) {
        if (Client* c = client_for(self)) { c->buf = *data; c->frames = frames; }
    }
    return hr;
}
// The DI sonar's main output (render thread of `c`, a usable client): its non-silent frames counted per second; the one writing the
// most is the main one. True when `c` is the main output now. Never blocks: atomics only (the log is the game thread's).
bool pick_main(Client* c, UINT32 written, DWORD flags) {
    const int me = static_cast<int>(c - g_clients);
    const uint64_t now = GetTickCount64();
    c->last_ms.store(now, std::memory_order_relaxed);
    if (!c->win_ms) c->win_ms = now;
    if (!(flags & AUDCLNT_BUFFERFLAGS_SILENT)) c->win_frames += written;
    if (now - c->win_ms >= 1000) {
        const uint32_t fps = static_cast<uint32_t>(static_cast<uint64_t>(c->win_frames) * 1000 / (now - c->win_ms));
        c->fps.store(fps, std::memory_order_relaxed);
        c->win_ms = now;
        c->win_frames = 0;
        int cur = g_main.load(std::memory_order_acquire);
        if (cur != me && fps > 0) {
            const Client* m = cur >= 0 ? &g_clients[cur] : nullptr;
            const bool gone = !m || m->refused || now - m->last_ms.load(std::memory_order_relaxed) > 1500;
            if ((gone || fps > m->fps.load(std::memory_order_relaxed) / 4 * 5) && g_main.compare_exchange_strong(cur, me, std::memory_order_acq_rel))
                g_main_serial.fetch_add(1, std::memory_order_release);
        }
    }
    return g_main.load(std::memory_order_acquire) == me;
}

HRESULT STDMETHODCALLTYPE h_ReleaseBuffer(IAudioRenderClient* self, UINT32 written, DWORD flags) {
    Client* c = find_render(self, false);
    const float target = g_target.load(std::memory_order_relaxed);
    const bool usable = c && !c->refused && c->buf && written && written <= c->frames;
    // the DI sonar (di_sonar.cpp): while its row is On, the main output picked; its pings go into that one, while one rings
    const bool ping = usable && disonar::render_on() && pick_main(c, written, flags) && disonar::render_busy();
    if (usable && (c->stage || target != 1.0f || ping)) {
        const bool staged = c->stage || target != 1.0f;
        if (staged && !c->stage) { c->stage = std::make_unique<Stage>(); c->stage->prepare(c->rate, c->channels); logf("master gain: stage on for client %p (gain %.3f)", self, target); }
        const size_t n = static_cast<size_t>(written) * c->channels;
        if (flags & AUDCLNT_BUFFERFLAGS_SILENT) { std::memset(c->buf, 0, static_cast<size_t>(written) * c->block); flags &= ~static_cast<DWORD>(AUDCLNT_BUFFERFLAGS_SILENT); }
        if (c->tmp.size() < n) c->tmp.resize(n);
        to_float(c->buf, c->fmt, n, c->tmp.data());
        if (c->fmt == Fmt::F32 && !plausible(c->tmp.data(), n)) {
            c->refused = true;
            logf("master gain: client %p sends values that are not audio (NaN / far above full scale): left alone from now on", self);
        } else {
            if (ping) disonar::render_mix(c->tmp.data(), written, c->channels, c->rate);   // before the gain: Master above 10 applies to the pings
            if (staged) c->stage->process(c->tmp.data(), written, target);
            from_float(c->tmp.data(), c->fmt, n, c->buf);
        }
    }
    if (c) c->buf = nullptr;
    return o_ReleaseBuffer(self, written, flags);
}

bool patch_slot(void** vtable, int index, void* fn, void** orig) {
    DWORD old = 0;
    if (!VirtualProtect(&vtable[index], sizeof(void*), PAGE_READWRITE, &old)) return false;
    *orig = vtable[index];
    vtable[index] = fn;
    VirtualProtect(&vtable[index], sizeof(void*), old, &old);
    return true;
}

bool g_installed = false, g_install_tried = false;
// Once, from the first frames: a throwaway shared client on the default device gives the vtables and the mix format
void install() {
    g_install_tried = true;
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool co = SUCCEEDED(hr);
    IMMDeviceEnumerator* en = nullptr;
    IMMDevice* dev = nullptr;
    IAudioClient* ac = nullptr;
    IAudioRenderClient* rc = nullptr;
    WAVEFORMATEX* mix = nullptr;
    bool ok = false;
    do {
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&en)))) break;
        if (FAILED(en->GetDefaultAudioEndpoint(eRender, eConsole, &dev))) break;
        if (FAILED(dev->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&ac)))) break;
        if (FAILED(ac->GetMixFormat(&mix)) || !mix) break;
        g_mix = read_format(mix);
        if (FAILED(ac->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, 10000000, 0, mix, nullptr))) break;
        if (FAILED(ac->GetService(__uuidof(IAudioRenderClient), reinterpret_cast<void**>(&rc)))) break;
        void** acvt = *reinterpret_cast<void***>(ac);
        void** rcvt = *reinterpret_cast<void***>(rc);
        // slots: IAudioClient 3 Initialize, 14 GetService; IAudioRenderClient 3 GetBuffer, 4 ReleaseBuffer
        ok = patch_slot(rcvt, 3, reinterpret_cast<void*>(&h_GetBuffer), reinterpret_cast<void**>(&o_GetBuffer)) &&
             patch_slot(rcvt, 4, reinterpret_cast<void*>(&h_ReleaseBuffer), reinterpret_cast<void**>(&o_ReleaseBuffer)) &&
             patch_slot(acvt, 3, reinterpret_cast<void*>(&h_Initialize), reinterpret_cast<void**>(&o_Initialize)) &&
             patch_slot(acvt, 14, reinterpret_cast<void*>(&h_GetService), reinterpret_cast<void**>(&o_GetService));
    } while (false);
    if (rc) rc->Release();
    if (ac) ac->Release();
    if (mix) CoTaskMemFree(mix);
    if (dev) dev->Release();
    if (en) en->Release();
    if (co) CoUninitialize();
    g_installed = ok;
    logf("master gain: sound-card stage %s (mix format %u Hz, %u channel(s), format %d)", ok ? "installed" : "NOT installed (no gain above 10)", g_mix.rate, g_mix.channels,
         static_cast<int>(g_mix.fmt));
}

}  // namespace

// ---- the row ------------------------------------------------------------------------------------------------------------------
// The game's Master Volume row (Options > Audio > General): its value unit's TypeId. Read 08/12: the slider (UIPartsSlider: RangeMin
// 0 / RangeMax 10, CurrentParam) and the unit's setting (OptionValueSetting.MaxValue 10) both stop at 10; with both at 20 the game
// itself steps 0..20, shows the number and the gauge, and writes ValueData.Value; that value is put back to 10 at once (the save and
// the audio parameter stay the game's, valid without us), the level above is ours.
constexpr int32_t kMasterTypeId = 550;
TD* t_menu = nullptr;
Method* m_active = nullptr;
Method* m_sl_set_range_max = nullptr;
Method* m_sl_set_value = nullptr;
API::Field* f_cur = nullptr;
bool g_row_logged = false;
void* g_row_slider = nullptr;               // the slider of the row last seen (a new one = the page was built again)
int g_row_frames = 0;
bool g_file_read = false, g_file_broken = false;
int g_file_level = kGameMax;
int g_written = -1;

void load_file() {
    g_file_read = true;
    const std::string text = read_file(kFile, 4096);
    bool ok = true;
    g_file_level = parse_level(text, ok);
    g_file_broken = !ok;
    logf("master gain: %s %s: level %d", kFile, text.empty() ? "not there" : ok ? "read" : "UNREADABLE (kept as it is)", g_file_level);
}
void save_file(int level) {
    if (g_file_broken || level == g_written) return;
    g_written = level;
    if (level == g_file_level) return;
    g_file_level = level;
    write_file(kFile, write_level(level));
}
Obj* running_menu() {
    if (!t_menu || !m_active) return nullptr;
    auto* fm = api().get_managed_singleton("app.UIFlowManager");
    Obj* hs = fm ? get_obj(fm, "_Handles") : nullptr;
    for (int i = 0, n = list_count(hs); i < n; ++i) {
        Obj* h = list_item(hs, i);
        Obj* p = h ? get_obj(h, "<Param>k__BackingField") : nullptr;
        if (!p || p->get_type_definition() != t_menu) continue;
        const Ret r = call(m_active, nullptr, { arg_obj(h) });
        if (!r.exception_thrown && (r.dword & 0xFF)) return p;
    }
    return nullptr;
}
Method* m_opt_get = nullptr;                // app.Option.GetOptionValue (static): the game's saved value of an option (550 = the master volume)
bool g_started = false;
// At the start (before any visit to Options): our level when the game's saved value is at its top
void start_level() {
    if (g_started || !m_opt_get) return;
    // the option is read from the save: not before the save is loaded (before it the game's value is its default, 10: a boost would be
    // applied over a player who set 3). SystemSaveManager.Loaded, read 08/12.
    Obj* save = api().get_managed_singleton("app.SystemSaveManager");
    if (!alive(save)) return;
    bool ok = false;
    const bool loaded = call_bool(save, "get_Loaded", {}, &ok);
    if (!ok || !loaded) return;
    const Ret r = call(m_opt_get, nullptr, { arg_i32(kMasterTypeId) });
    if (r.exception_thrown) return;
    const int gv = static_cast<int32_t>(r.dword);
    if (gv < 0 || gv > 100) return;               // not an option value yet (the save is not loaded)
    g_started = true;
    load_file();
    const int level = reconcile(g_file_level, gv);
    set_level(level);
    logf("master gain: start: the game's master volume %d, file level %d: level %d (gain %.2f dB)", gv, g_file_level, level, gain_db(level));
}
void* f_arg(double v) { void* a = nullptr; std::memcpy(&a, &v, sizeof a); return a; }

void row_frame() {
    Obj* menu = running_menu();
    if (!menu) { g_row_slider = nullptr; return; }
    Obj* grp = get_obj(menu, "mSubListGroup");
    Obj* kids = grp ? get_obj(grp, "_Children") : nullptr;
    for (int i = 0, n = list_count(kids); i < n; ++i) {
        Obj* unit = list_item(kids, i);
        if (!alive(unit)) continue;
        Obj* ud = get_obj(unit, "UnitData");
        Obj* vd = alive(ud) ? get_obj(ud, "ValueData") : nullptr;
        int32_t tid = 0;
        if (!alive(vd) || !get_i32(vd, "TypeId", tid) || tid != kMasterTypeId) continue;
        Obj* sl = get_obj(unit, "ItemParts_Slider");
        Obj* vs = get_obj(ud, "<ValueSetting>k__BackingField");
        if (!alive(sl) || !alive(vs)) return;
        if (!m_sl_set_range_max) { m_sl_set_range_max = method_of(sl->get_type_definition(), "set_RangeMax", 1); m_sl_set_value = method_of(sl->get_type_definition(), "setValue", 1); }
        int32_t gv = 0, maxv = 0;
        get_i32(vd, "Value", gv);
        get_i32(vs, "MaxValue", maxv);
        // CurrentParam is a float property: read from its backing field (a float return of a call came back as 0)
        if (!f_cur) f_cur = field_of(sl->get_type_definition(), "<CurrentParam>k__BackingField");
        float curf = static_cast<float>(gv);
        if (void* raw = f_cur ? f_cur->get_data_raw(sl, false) : nullptr) std::memcpy(&curf, raw, sizeof curf);
        const int cur = static_cast<int>(std::lround(curf));
        if (!g_file_read) load_file();
        const bool fresh = maxv != kLevelMax || sl != g_row_slider;
        if (fresh) {
            // a page just built: the setting and the slider go to 20; the level shown is ours when the game's value is at its top
            set_i32(vs, "MaxValue", kLevelMax);
            if (m_sl_set_range_max) call(m_sl_set_range_max, sl, { f_arg(kLevelMax) });
            const int level = reconcile(g_file_level, gv);
            if (m_sl_set_value && level != cur) call(m_sl_set_value, sl, { f_arg(level) });
            g_row_slider = sl;
            set_level(level);
            if (!g_row_logged) { g_row_logged = true; logf("master gain: the Master Volume row goes to %d (game's value %d, level %d)", kLevelMax, gv, level); }
            return;
        }
        // live: the slider's number is the level; the game's own value never above 10
        const int level = clamp_level(cur);
        if (gv > kGameMax) set_i32(vd, "Value", kGameMax);
        if (level != g_level.load()) { set_level(level); logf("master gain: level %d (game's value %d, gain %.2f dB)", level, game_value_of(level), gain_db(level)); }
        if (!(g_row_frames++ % 30) || level > kGameMax) save_file(level);
        return;
    }
    g_row_slider = nullptr;
}

void set_level(int level) {
    level = clamp_level(level);
    g_level.store(level);
    g_target.store(g_installed ? gain_of(level) : 1.0f);
}

bool installed() { return g_installed; }
bool main_alive() {
    const int m = g_main.load(std::memory_order_acquire);
    if (m < 0 || m >= kMaxClients) return false;
    const Client& c = g_clients[m];
    return !c.refused && GetTickCount64() - c.last_ms.load(std::memory_order_relaxed) < 500;
}
bool main_changed(std::string& desc) {
    static int seen = 0;
    const int s = g_main_serial.load(std::memory_order_acquire);
    if (s == seen) return false;
    seen = s;
    const int m = g_main.load(std::memory_order_acquire);
    if (m < 0 || m >= kMaxClients) { desc = "none"; return true; }
    const Client& c = g_clients[m];
    static const char* const kFmt[] = { "unknown", "float32", "int16", "int24", "int32" };
    int others = 0;
    { std::lock_guard<std::mutex> lk(g_clients_mu); for (const auto& o : g_clients) others += o.render && &o != &c; }
    char b[256];
    snprintf(b, sizeof b, "render client %p (%u Hz, %u channel(s), %s, %u non-silent frames/s; %d other client(s) seen)", c.render, c.rate, c.channels,
             kFmt[static_cast<int>(c.fmt) < 5 ? static_cast<int>(c.fmt) : 0], c.fps.load(std::memory_order_relaxed), others);
    desc = b;
    return true;
}

void frame() {
    if (!g_install_tried) { install(); auto* tdb = api().tdb();
        t_menu = tdb->find_type("app.UIOptionSettingMenu.OptionMenuParam");
        if (TD* fm = tdb->find_type("app.UIFlowManager")) m_active = method_of(fm, "Active", 1);
        if (TD* opt = tdb->find_type("app.Option")) m_opt_get = method_of(opt, "GetOptionValue", 1); }
    if (!g_installed) return;
    static int n = 0;
    if (++n % 2) return;                      // every other frame: the clamp is in place long before the save
    try { start_level(); row_frame(); } catch (...) { logf("master gain: EXCEPTION in the row"); }
}

}  // namespace slots::mastergain
