// SF6 OVERDRIVE MANAGER -- the Slots Loader's paks built by the Manager (pak_build.hpp).
#define NOMINMAX
#include "pak_build.hpp"

#include <windows.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

#include "../../updater/src/update_fs.hpp"
#include "pak.hpp"
#include "sorter.hpp"
#include "suite_update.hpp"

// This process loads amd_ags_x64.dll only to build the paks: its DllMain does nothing here (proxy/slots_proxy.cpp, build_host)
extern "C" __declspec(dllexport) int SF6SlotsLoader_BuildHost = 1;

namespace {

constexpr const char* kBuildExport = "SF6SlotsLoader_Build";
constexpr uint64_t kGB = uint64_t(1) << 30;

typedef void (*BuildProgress)(void* ctx, int permille, int phase);
typedef int (*BuildFn)(int abi, BuildProgress progress, void* ctx);

// ---- the DLL's file, read as a PE image (nothing loaded): does it export `name`? ----
bool dll_exports(const std::wstring& path, const char* name) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    std::string b;
    if (GetFileSizeEx(f, &size) && size.QuadPart > 0 && size.QuadPart <= (64 << 20)) {
        b.resize(size_t(size.QuadPart));
        DWORD got = 0;
        if (!ReadFile(f, &b[0], DWORD(b.size()), &got, nullptr) || got != b.size()) b.clear();
    }
    CloseHandle(f);
    auto u16 = [&](uint64_t o, uint32_t* v) { if (o + 2 > b.size()) return false; uint16_t x; std::memcpy(&x, b.data() + o, 2); *v = x; return true; };
    auto u32 = [&](uint64_t o, uint32_t* v) { if (o + 4 > b.size()) return false; std::memcpy(v, b.data() + o, 4); return true; };
    uint32_t mz = 0, pe = 0, sig = 0, nsec = 0, optsize = 0, magic = 0, ndirs = 0, exp_rva = 0;
    if (!u16(0, &mz) || mz != 0x5A4D || !u32(0x3C, &pe) || !u32(pe, &sig) || sig != 0x00004550) return false;
    const uint64_t coff = uint64_t(pe) + 4, opt = coff + 20;
    if (!u16(coff + 2, &nsec) || !u16(coff + 16, &optsize) || !u16(opt, &magic) || magic != 0x20B || optsize < 120) return false;
    if (!u32(opt + 108, &ndirs) || ndirs < 1 || !u32(opt + 112, &exp_rva) || !exp_rva || nsec == 0 || nsec > 96) return false;
    // a virtual address -> its offset in the file (inside one section's bytes)
    auto at = [&](uint32_t rva, uint32_t n, uint64_t* off) {
        for (uint32_t i = 0; i < nsec; ++i) {
            const uint64_t row = opt + optsize + uint64_t(i) * 40;
            uint32_t va = 0, rawsize = 0, raw = 0;
            if (!u32(row + 12, &va) || !u32(row + 16, &rawsize) || !u32(row + 20, &raw)) return false;
            if (rva < va || uint64_t(rva) - va + n > rawsize) continue;
            *off = uint64_t(raw) + (rva - va);
            return *off + n <= b.size();
        }
        return false;
    };
    uint64_t dir = 0, o = 0;
    uint32_t nnames = 0, names = 0;
    if (!at(exp_rva, 40, &dir) || !u32(dir + 24, &nnames) || !u32(dir + 32, &names) || nnames > 65536) return false;
    const size_t want = std::strlen(name) + 1;
    for (uint32_t i = 0; i < nnames; ++i) {
        uint32_t name_rva = 0;
        if (!at(names + i * 4, 4, &o) || !u32(o, &name_rva)) return false;
        if (at(name_rva, uint32_t(want), &o) && std::memcmp(b.data() + o, name, want) == 0) return true;
    }
    return false;
}

std::string narrow_acp(const std::wstring& w) {
    const int n = WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string s(size_t(n - 1), '\0');
    WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, &s[0], n, nullptr, nullptr);
    return s;
}

// The bytes of a mod folder's files, its .cache folders (archives the loaders unpacked) left out
uint64_t sources_size(const std::wstring& dir) {
    uint64_t total = 0;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((L"\\\\?\\" + dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        const std::wstring n = fd.cFileName;
        if (n == L"." || n == L".." || n == L".cache") continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) total += sources_size(dir + L"\\" + n);
        else total += (uint64_t(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return total;
}

// What a build needs free on the game's drive: the costume pak is built beside the one in place (the stage pak is replaced
// first), so its size; without one, twice the mods it is built from. 2 GB more for the rest (registries, unpacked archives).
uint64_t space_needed(const std::wstring& game_dir) {
    uint64_t costume = 0;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((game_dir + L"\\re_chunk_000.pak.patch_*.pak").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            const uint64_t size = (uint64_t(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow;
            uint32_t entries = 0;
            if (classify_patch_pak(narrow_acp(game_dir + L"\\" + fd.cFileName).c_str(), &entries) == PatchPakKind::Costume && entries > 1)
                costume += size;
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (!costume) {
        const std::wstring rf = game_dir + L"\\reframework\\";
        for (const wchar_t* m : { L"costume_mods", L"costume_mods_nsfw", L"stage_mods", L"title_mods", L"ui_mods", L"music_mods", L"sound_mods", L"vfx_mods" })
            costume += 2 * sources_size(rf + m);
    }
    return costume + 2 * kGB;
}

double now_s() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void log_line(const std::wstring& game_dir, const std::string& line) { suite_log(game_dir, "paks: " + line); }

// What a result code of SF6SlotsLoader_Build (or of the child) says, for update.log
std::string result_text(int code) {
    if (code == 10) return "the game's amd_ags_x64.dll has no " + std::string(kBuildExport);
    if (code == 11) return "the game's amd_ags_x64.dll could not be loaded here (Smart App Control, or another program's file?)";
    if (code == 12) return "the loader refused the build (another abi)";
    if (code == 13) return "the build process could not be started";
    if (code == 14) return "the build process ended without a result (killed, or a fault outside the passes)";
    std::string s;
    if (code & 1) s += "the stage pass wrote an ERROR line (SF6_StageSlots.log)";
    if (code & 2) s += std::string(s.empty() ? "" : "; ") + "the costume pass failed (SF6_CostumeLoader.log)";
    if (code & 4) s += std::string(s.empty() ? "" : "; ") + "a pass faulted";
    return s.empty() ? "code " + std::to_string(code) : s;
}

// ---- the child: this exe again, --pak-build-child; its lines read as they come ----
std::atomic<unsigned long> g_child_pid{ 0 };   // the build child's, while it runs (its progress file names it)
struct ChildOut {
    int code = 14;                 // result_text's codes; 14 until a "result" line comes
};

ChildOut run_child(const std::wstring& game_dir, const std::function<void(int permille, int phase)>& progress) {
    ChildOut r;
    const std::wstring exe = self_exe_path();
    if (exe.empty()) { r.code = 13; return r; }
    SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) { r.code = 13; return r; }
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    // only the pipe goes to the child
    SIZE_T attr_size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &attr_size);
    std::vector<unsigned char> attr_buf(attr_size);
    auto* attrs = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attr_buf.data());
    bool attrs_ok = InitializeProcThreadAttributeList(attrs, 1, 0, &attr_size) &&
                    UpdateProcThreadAttribute(attrs, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &wr, sizeof(wr), nullptr, nullptr);
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof(si);
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdOutput = wr;
    si.StartupInfo.hStdError = wr;
    si.lpAttributeList = attrs_ok ? attrs : nullptr;
    std::wstring dir = game_dir;
    while (!dir.empty() && (dir.back() == L'\\' || dir.back() == L'/')) dir.pop_back();
    std::wstring cmd = L"\"" + exe + L"\" --pak-build-child --game \"" + dir + L"\"";
    PROCESS_INFORMATION pi{};
    const BOOL started = CreateProcessW(exe.c_str(), &cmd[0], nullptr, nullptr, TRUE,
                                        CREATE_NO_WINDOW | (attrs_ok ? EXTENDED_STARTUPINFO_PRESENT : 0), nullptr, nullptr,
                                        &si.StartupInfo, &pi);
    if (attrs_ok) DeleteProcThreadAttributeList(attrs);
    CloseHandle(wr);
    if (!started) { CloseHandle(rd); r.code = 13; return r; }
    CloseHandle(pi.hThread);
    g_child_pid.store(pi.dwProcessId);
    std::string pending;
    char buf[4096];
    DWORD got = 0;
    while (ReadFile(rd, buf, sizeof(buf), &got, nullptr) && got) {
        pending.append(buf, got);
        for (size_t nl; (nl = pending.find('\n')) != std::string::npos;) {
            std::string line = pending.substr(0, nl);
            pending.erase(0, nl + 1);
            while (!line.empty() && line.back() == '\r') line.pop_back();
            int a = 0, b = 0;
            if (sscanf_s(line.c_str(), "progress %d %d", &a, &b) == 2) progress(a, b);
            else if (sscanf_s(line.c_str(), "result %d", &a) == 1) r.code = a;
        }
    }
    CloseHandle(rd);
    WaitForSingleObject(pi.hProcess, INFINITE);   // the pipe closed: it is ending
    CloseHandle(pi.hProcess);
    g_child_pid.store(0);
    return r;
}

// The loader's progress file (proxy/slots_proxy.cpp: "v1", the writer's pid, the phase, the step's name, done, total; one line each),
// written beside its data while the build runs. Only the build child's own pid is believed: a file left by an older run, another
// build or a loader that writes none says nothing, and the window shows the percentage alone. Never throws, never waits.
int read_step_file(const std::wstring& game_dir, unsigned long child_pid, uint64_t* done, uint64_t* total) {
    *done = *total = 0;
    if (!child_pid || game_dir.empty()) return PakBuildView::None;
    std::wstring dir = game_dir;
    while (!dir.empty() && (dir.back() == L'\\' || dir.back() == L'/')) dir.pop_back();
    HANDLE f = CreateFileW((dir + L"\\reframework\\data\\SF6_CostumeSlots_data\\build_progress.txt").c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return PakBuildView::None;
    char buf[512];
    DWORD got = 0;
    const BOOL ok = ReadFile(f, buf, sizeof(buf) - 1, &got, nullptr);
    CloseHandle(f);
    if (!ok || !got) return PakBuildView::None;
    buf[got] = 0;
    std::vector<std::string> L;
    for (char* p = buf; *p;) {
        char* e = strchr(p, '\n');
        if (!e) break;   // a line without its end: cut short, not believed
        L.emplace_back(p, e - p);
        p = e + 1;
    }
    if (L.size() < 6 || L[0] != "v1") return PakBuildView::None;
    if (strtoul(L[1].c_str(), nullptr, 10) != child_pid) return PakBuildView::None;
    const int phase = atoi(L[2].c_str());
    const std::string& n = L[3];
    *done = strtoull(L[4].c_str(), nullptr, 10);
    *total = strtoull(L[5].c_str(), nullptr, 10);
    if (phase == 0) { *done = *total = 0; return PakBuildView::None; }   // waiting for another build
    if (phase == 1) { *done = *total = 0; return PakBuildView::Stages; }
    if (n == "outfits.scan") { if (*done < *total) ++*done; return PakBuildView::Scan; }   // done = the one being opened
    *done = *total = 0;
    if (n == "mods scanned") return PakBuildView::Assign;
    if (n == "slots assigned" || n == "outfits.assemble") return PakBuildView::Assemble;
    if (n == "files assembled") return PakBuildView::Check;
    if (n == "slots checked" || n == "colour swatches made") return PakBuildView::Swatches;
    if (n == "game outfits' swatches made" || n == "pak.write" || n == "new pak written" || n == "pak in place") return PakBuildView::WritePak;
    if (n == "game files read") return PakBuildView::ReadGame;
    return PakBuildView::ReadGame;
}

// ---- the window's build: one thread, one build at a time ----
struct Shared {
    std::mutex m;
    HWND hwnd = nullptr;
    std::wstring game_dir;
    std::string why;
    bool running = false, again = false;
    HANDLE stop = nullptr;                       // set when the window closes
    std::atomic<int> state{ PakBuildView::Idle }, permille{ 0 }, need_gb{ 0 };
    double last_paint = 0;
};
Shared g;

void repaint(bool now) {
    const double t = now_s();
    if (!now && t - g.last_paint < 0.25) return;
    g.last_paint = t;
    HWND h = nullptr;
    {
        std::lock_guard<std::mutex> lk(g.m);
        h = g.hwnd;
    }
    if (h) InvalidateRect(h, nullptr, FALSE);
}

// Waits while the game runs: its process waited on (an event, as the Home's install waits), every copy of it in turn; a process
// that cannot be opened looked at again every 2 s. False when the window closed meanwhile (g.stop).
bool wait_for_game() {
    while (game_process_running()) {
        if (HANDLE game = static_cast<HANDLE>(game_process_handle())) {
            HANDLE both[2] = { game, g.stop };
            const DWORD w = WaitForMultipleObjects(2, both, FALSE, INFINITE);
            CloseHandle(game);
            if (w == WAIT_OBJECT_0 + 1) return false;
        } else if (WaitForSingleObject(g.stop, 2000) == WAIT_OBJECT_0) {
            return false;
        }
    }
    return true;
}

// One build, the window's and --pak-build's: the gate, the wait for the game, the child, update.log. on(): each state and the
// child's progress. running: -1 the game's process looked at (and waited for), 0 / 1 as if it were not / were running (tests:
// Waiting returned, nothing waited for).
struct Outcome {
    PakBuildView::State state = PakBuildView::Idle;
    int code = -1;          // the child's (result_text)
    std::string why;        // the gate's refusal, or result_text
    double secs = 0;
    uint64_t need = 0, have = 0;
};
Outcome build_once(const std::wstring& dir, const std::string& why, int running,
                   const std::function<void(PakBuildView::State, int permille, int phase)>& on) {
    Outcome o;
    const double t_gate = step_clock();
    o.why = pak_build_gate(dir, &o.need, &o.have);
    const double gate_ms = (step_clock() - t_gate) * 1000.0;
    if (o.why.empty() && (running == 1 || (running < 0 && game_process_running()))) {
        on(PakBuildView::Waiting, 0, 0);
        log_line(dir, "asked (" + why + ") while the game runs: built once it is closed");
        if (running == 1 || !wait_for_game()) { o.state = PakBuildView::Waiting; return o; }   // the window closed
        o.why = pak_build_gate(dir, &o.need, &o.have);   // what the game's start changed
    }
    if (!o.why.empty()) {
        o.state = o.need && o.have < o.need ? PakBuildView::NoSpace : PakBuildView::Idle;
        if (o.state == PakBuildView::NoSpace) log_line(dir, "not built (" + why + "): " + o.why);
        on(o.state, 0, 0);
        return o;
    }
    on(PakBuildView::Building, 0, 0);
    const double t0 = now_s();
    // timing.log: when each phase of the child's first started (0 waits for another build, 1 the stage pass, 2 the costume pass)
    double phase_at[3] = { -1, -1, -1 };
    const ChildOut r = run_child(dir, [&](int permille, int phase) {
        if (phase >= 0 && phase < 3 && phase_at[phase] < 0) phase_at[phase] = now_s();
        on(PakBuildView::Building, permille, phase);
    });
    o.secs = now_s() - t0;
    o.code = r.code;
    {
        const double end = t0 + o.secs;
        const double s1 = phase_at[1] >= 0 ? phase_at[1] : (phase_at[2] >= 0 ? phase_at[2] : end);
        const double s2 = phase_at[2] >= 0 ? phase_at[2] : end;
        char t[260];
        snprintf(t, sizeof t, "build (%s): gate %.0f ms, child up %.0f ms, waited %.0f ms, stage pass %.0f ms, costume pass %.0f ms, "
                 "total %.0f ms, code %d", why.c_str(), gate_ms, ((phase_at[0] >= 0 ? phase_at[0] : s1) - t0) * 1000.0,
                 phase_at[0] >= 0 ? (s1 - phase_at[0]) * 1000.0 : 0.0, (s2 - s1) * 1000.0, (end - s2) * 1000.0, o.secs * 1000.0, r.code);
        step_log(t);
    }
    char secs[32];
    snprintf(secs, sizeof secs, "%.1f s", o.secs);
    if (r.code == 0) {
        o.state = PakBuildView::Done;
        log_line(dir, "built (" + why + ") in " + secs + ": the game's next start finds them up to date");
    } else {
        o.state = PakBuildView::Failed;
        o.why = result_text(r.code);
        log_line(dir, "the build (" + why + ") did not end well after " + secs + ": " + o.why + ": the game builds them at its start");
    }
    on(o.state, 1000, 2);
    return o;
}

void window_thread() {
    for (;;) {
        std::wstring dir;
        std::string why;
        {
            std::lock_guard<std::mutex> lk(g.m);
            dir = g.game_dir;
            why = g.why;
            g.again = false;
        }
        const Outcome o = build_once(dir, why, -1, [](PakBuildView::State s, int permille, int) {
            const bool changed = g.state.exchange(s) != s;
            g.permille.store(permille);
            repaint(changed);
        });
        if (o.state == PakBuildView::NoSpace) {
            g.need_gb.store(int((o.need + kGB - 1) / kGB));
            repaint(true);
        }
        if (o.state == PakBuildView::Waiting) return;   // the window closed while it waited
        std::lock_guard<std::mutex> lk(g.m);
        if (!g.again) { g.running = false; return; }
    }
}

}  // namespace

std::string pak_build_gate(const std::wstring& game_dir, uint64_t* need, uint64_t* have) {
    if (need) *need = 0;
    if (have) *have = 0;
    if (game_dir.empty() || !is_game_dir(game_dir)) return "no game folder";
    const double t0 = step_clock();
    if (!dll_exports(game_dir + L"\\amd_ags_x64.dll", kBuildExport))
        return "no Slots Loader that builds outside the game in that folder (none, an older one, or another program's amd_ags_x64.dll)";
    const double t1 = step_clock();
    if (sf6up::manager_mode(game_dir)) return "the Slotsloader Manager's install (Manager mode): its paks are left to it";
    const double t2 = step_clock();
    const uint64_t n = space_needed(game_dir);
    char t[120];
    snprintf(t, sizeof t, "gate: the loader's export %.0f ms, Manager mode %.0f ms, free space %.0f ms", (t1 - t0) * 1000.0,
             (t2 - t1) * 1000.0, (step_clock() - t2) * 1000.0);
    step_log(t);
    ULARGE_INTEGER free_bytes{};
    if (!GetDiskFreeSpaceExW(game_dir.c_str(), &free_bytes, nullptr, nullptr)) return "";   // not known: the loader says if it fails
    if (need) *need = n;
    if (have) *have = free_bytes.QuadPart;
    if (free_bytes.QuadPart < n) {
        char t[160];
        snprintf(t, sizeof t, "not enough free space on the game's drive: %.1f GB free, about %.1f GB needed",
                 free_bytes.QuadPart / double(kGB), n / double(kGB));
        return t;
    }
    return "";
}

void pak_build_request(void* hwnd, const std::wstring& game_dir, const char* why) {
    std::lock_guard<std::mutex> lk(g.m);
    g.hwnd = static_cast<HWND>(hwnd);
    g.game_dir = game_dir;
    g.why = why ? why : "";
    if (!g.stop) g.stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (g.running) { g.again = true; return; }
    g.running = true;
    g.again = false;
    std::thread(window_thread).detach();
}

PakBuildView pak_build_view() {
    PakBuildView v;
    v.state = PakBuildView::State(g.state.load());
    v.permille = g.permille.load();
    v.need_gb = g.need_gb.load();
    if (v.state == PakBuildView::Building) {
        std::wstring dir;
        {
            std::lock_guard<std::mutex> lk(g.m);
            dir = g.game_dir;
        }
        v.step = read_step_file(dir, g_child_pid.load(), &v.step_done, &v.step_total);
    }
    // tests (--shot): SF6_PAK_BUILD_VIEW=<state>:<number>[:<step>:<done>:<total>], state 1..5 as PakBuildView::State, the number its per mille / GB
    static const PakBuildView forced = [] {
        PakBuildView f;
        f.state = PakBuildView::State(-1);
        char t[32] = {};
        if (GetEnvironmentVariableA("SF6_PAK_BUILD_VIEW", t, sizeof t) > 0) {
            int s = 0, n = 0, st = 0, d = 0, tot = 0;   // optional: :<step>:<done>:<total> (PakBuildView::Step)
            if (sscanf_s(t, "%d:%d:%d:%d:%d", &s, &n, &st, &d, &tot) >= 2 && s >= 1 && s <= 5) {
                f.state = PakBuildView::State(s); f.permille = n; f.need_gb = n;
                f.step = st; f.step_done = d; f.step_total = tot;
            }
        }
        return f;
    }();
    if (forced.state != PakBuildView::State(-1)) return forced;
    return v;
}

void pak_build_stop() {
    std::lock_guard<std::mutex> lk(g.m);
    g.hwnd = nullptr;
    if (g.stop) SetEvent(g.stop);
}

int pak_build_cli(const std::wstring& game_dir, int running, void (*out)(const std::string&)) {
    if (!g.stop) g.stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);   // never set: no window to close
    int last = -1;
    const Outcome o = build_once(game_dir, "asked on the command line", running, [&](PakBuildView::State s, int permille, int phase) {
        if (s == PakBuildView::Waiting) out("waiting");
        if (s != PakBuildView::Building || (permille == last && phase != 0)) return;
        last = permille;
        uint64_t d = 0, t = 0;
        const int st = read_step_file(game_dir, g_child_pid.load(), &d, &t);
        out("progress " + std::to_string(permille) + " " + std::to_string(phase) + " step " + std::to_string(st) + " " +
            std::to_string(d) + " " + std::to_string(t));
    });
    static const char* const names[] = { "skipped", "waiting", "building", "done", "failed", "no_space" };
    std::string w;
    for (char c : o.why) { if (c == '"' || c == '\\') w += '\\'; w += c; }
    char t[160];
    snprintf(t, sizeof t, "\"code\":%d,\"seconds\":%.1f,\"need_gb\":%.1f,\"free_gb\":%.1f", o.code, o.secs, o.need / double(kGB),
             o.have / double(kGB));
    out(std::string("{\"pak_build\":\"") + names[o.state] + "\"," + t + ",\"why\":\"" + w + "\"}");
    return o.state == PakBuildView::Done ? 0 : o.state == PakBuildView::Failed ? 1 : o.state == PakBuildView::Waiting ? 3 : 2;
}

int pak_build_read_step(const std::wstring& game_dir, unsigned long child_pid, uint64_t* done, uint64_t* total) {
    return read_step_file(game_dir, child_pid, done, total);
}

int pak_build_child(const std::wstring& game_dir, void* out_handle) {
    const HANDLE out = static_cast<HANDLE>(out_handle);
    struct Ctx { HANDLE out; };
    Ctx ctx{ out };
    auto say = [](HANDLE h, const std::string& line) {
        if (!h || h == INVALID_HANDLE_VALUE) return;
        const std::string l = line + "\n";
        DWORD w = 0;
        WriteFile(h, l.data(), DWORD(l.size()), &w, nullptr);   // the Manager gone: the build goes on all the same
    };
    std::wstring dir = game_dir;
    while (!dir.empty() && (dir.back() == L'\\' || dir.back() == L'/')) dir.pop_back();
    const std::wstring dll = dir + L"\\amd_ags_x64.dll";
    if (!dll_exports(dll, kBuildExport)) { say(out, "result 10"); return 10; }
    // the DLL's own C runtime prints the costume loader's lines to the process's standard output: nowhere
    HANDLE nul = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    SetStdHandle(STD_OUTPUT_HANDLE, nul);
    SetStdHandle(STD_ERROR_HANDLE, nul);
    HMODULE h = LoadLibraryExW(dll.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!h) { say(out, "result 11 " + std::to_string(GetLastError())); return 11; }
    const BuildFn build = reinterpret_cast<BuildFn>(GetProcAddress(h, kBuildExport));
    if (!build) { say(out, "result 10"); return 10; }
    const int rc = build(1, [](void* c, int permille, int phase) {
        const HANDLE o = static_cast<Ctx*>(c)->out;
        const std::string l = "progress " + std::to_string(permille) + " " + std::to_string(phase) + "\n";
        DWORD w = 0;
        WriteFile(o, l.data(), DWORD(l.size()), &w, nullptr);
    }, &ctx);
    const int code = rc < 0 ? 12 : rc;
    say(out, "result " + std::to_string(code));
    return code;
}
