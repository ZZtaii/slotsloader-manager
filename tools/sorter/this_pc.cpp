// SF6 OVERDRIVE MANAGER on this PC (this_pc.hpp)
#include "this_pc.hpp"

#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <functional>

#include "../../updater/src/update_logic.hpp"
#include "sorter.hpp"
#include "suite_update.hpp"
#include "version.hpp"

namespace {

const wchar_t* const kLinkName = L"SF6 OVERDRIVE MANAGER.lnk";
const wchar_t* const kExeName = L"SF6_OVERDRIVE_Manager.exe";

std::wstring profile_root() {
    if (const wchar_t* t = _wgetenv(L"SF6_OVERDRIVE_PROFILE")) if (*t) return t;
    return L"";
}

std::wstring known(REFKNOWNFOLDERID id) {
    wchar_t* p = nullptr;
    std::wstring s;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p)) && p) s = p;
    if (p) CoTaskMemFree(p);
    return s;
}

bool exists(const std::wstring& p) { return !p.empty() && GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }

std::wstring parent(const std::wstring& p) {
    const size_t k = p.find_last_of(L"\\/");
    return k == std::wstring::npos ? L"" : p.substr(0, k);
}

bool same_file(const std::wstring& a, const std::wstring& b) {
    wchar_t fa[MAX_PATH * 2], fb[MAX_PATH * 2];
    if (!GetFullPathNameW(a.c_str(), MAX_PATH * 2, fa, nullptr) || !GetFullPathNameW(b.c_str(), MAX_PATH * 2, fb, nullptr)) return false;
    return CompareStringOrdinal(fa, -1, fb, -1, TRUE) == CSTR_EQUAL;
}

// A suffix of the test profile (its own mutex and window class): "" for the user's own
std::wstring instance_suffix() {
    std::wstring r = profile_root();
    if (r.empty()) return L"";
    CharLowerBuffW(r.data(), (DWORD)r.size());
    wchar_t b[32];
    swprintf(b, 32, L"_test_%08zx", std::hash<std::wstring>{}(r) & 0xFFFFFFFFu);
    return b;
}

bool make_link(const std::wstring& lnk, const std::wstring& target, const std::wstring& args, std::string* why) {
    SHCreateDirectoryExW(nullptr, parent(lnk).c_str(), nullptr);
    IShellLinkW* sl = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&sl));
    if (FAILED(hr) || !sl) { if (why) *why = "no shell link (" + std::to_string((long)hr) + ")"; return false; }
    sl->SetPath(target.c_str());
    sl->SetArguments(args.c_str());
    sl->SetWorkingDirectory(parent(target).c_str());
    sl->SetDescription(L"SF6 OVERDRIVE MANAGER");
    sl->SetIconLocation(target.c_str(), 0);
    IPersistFile* pf = nullptr;
    hr = sl->QueryInterface(IID_PPV_ARGS(&pf));
    if (SUCCEEDED(hr) && pf) {
        hr = pf->Save(lnk.c_str(), TRUE);
        pf->Release();
    }
    sl->Release();
    if (FAILED(hr)) { if (why) *why = "shortcut not written: " + to_utf8(lnk) + " (" + std::to_string((long)hr) + ")"; return false; }
    return true;
}

bool delete_if_there(const std::wstring& p, std::string* why) {
    if (!exists(p) || DeleteFileW(p.c_str())) return true;
    if (why && why->empty()) *why = to_utf8(p) + ": " + win_error(GetLastError());
    return false;
}

// `exe args`, its standard output read (wait: up to `ms`); false when it does not start
bool run_capture(const std::wstring& exe, const std::wstring& args, DWORD ms, std::string* out) {
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return false;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = wr;
    si.hStdError = wr;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"\"" + exe + L"\" " + args;
    const bool ok = CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, parent(exe).c_str(), &si, &pi);
    CloseHandle(wr);
    if (!ok) { CloseHandle(rd); return false; }
    WaitForSingleObject(pi.hProcess, ms);
    std::string s;
    DWORD avail = 0;
    while (PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr) && avail) {
        char buf[512];
        DWORD n = 0;
        if (!ReadFile(rd, buf, sizeof buf, &n, nullptr) || !n) break;
        s.append(buf, n);
    }
    CloseHandle(rd);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (out) *out = s;
    return true;
}

HANDLE g_mutex = nullptr;

}  // namespace

// The exe keeps its path when it is replaced, so the taskbar and the shortcuts go on showing the icon the shell cached for it. A newer
// write time on the shortcuts and an update notice on each item and then a global one make the shell read the icons again. Called right
// after the installed exe is replaced (install, hand-over, self-update): the new exe is in place by then, and a later start would be
// too late to know it was just replaced.
void refresh_shell_icons() {
    const PcPaths p = pc_paths();
    const std::wstring items[] = { p.install_exe, p.desktop_lnk, p.menu_lnk, p.startup_lnk };
    for (const std::wstring& it : items) {
        if (!exists(it)) continue;
        if (&it != &items[0]) {   // the shortcuts only: the exe's own time is new already
            HANDLE h = CreateFileW(it.c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
            if (h != INVALID_HANDLE_VALUE) {
                FILETIME now;
                GetSystemTimeAsFileTime(&now);
                SetFileTime(h, nullptr, nullptr, &now);
                CloseHandle(h);
            }
        }
        SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW | SHCNF_FLUSHNOWAIT, it.c_str(), nullptr);
    }
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST | SHCNF_FLUSHNOWAIT, nullptr, nullptr);
}

PcPaths pc_paths() {
    PcPaths p;
    const std::wstring root = profile_root();
    const std::wstring local = root.empty() ? known(FOLDERID_LocalAppData) : root + L"\\LocalAppData";
    const std::wstring desktop = root.empty() ? known(FOLDERID_Desktop) : root + L"\\Desktop";
    const std::wstring programs = root.empty() ? known(FOLDERID_Programs) : root + L"\\StartMenu\\Programs";
    const std::wstring startup = root.empty() ? known(FOLDERID_Startup) : root + L"\\Startup";
    if (!local.empty()) {
        p.install_dir = local + L"\\Programs\\SF6 OVERDRIVE Manager";
        p.install_exe = p.install_dir + L"\\" + kExeName;
    }
    if (!desktop.empty()) p.desktop_lnk = desktop + L"\\" + kLinkName;
    if (!programs.empty()) p.menu_lnk = programs + L"\\" + kLinkName;
    if (!startup.empty()) p.startup_lnk = startup + L"\\" + kLinkName;
    return p;
}

bool pc_test_profile() { return !profile_root().empty(); }
bool pc_installed() { return exists(pc_paths().install_exe); }
bool pc_running_installed() { return pc_installed() && same_file(self_exe_path(), pc_paths().install_exe); }
bool pc_startup_on() { return exists(pc_paths().startup_lnk); }
bool pc_any() {
    const PcPaths p = pc_paths();
    return exists(p.install_dir) || exists(p.desktop_lnk) || exists(p.menu_lnk) || exists(p.startup_lnk);
}

bool pc_install(std::string* why) {
    const PcPaths p = pc_paths();
    if (p.install_exe.empty()) { if (why) *why = "no LocalAppData folder"; return false; }
    if (!pc_running_installed()) {
        const std::wstring self = self_exe_path();
        SHCreateDirectoryExW(nullptr, p.install_dir.c_str(), nullptr);
        const std::wstring fresh = p.install_exe + L".new";
        if (!CopyFileW(self.c_str(), fresh.c_str(), FALSE)) { if (why) *why = "copy: " + win_error(GetLastError()); return false; }
        if (!MoveFileExW(fresh.c_str(), p.install_exe.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            // the installed copy runs: renamed out of the way (deleted at its next start, self_cleanup), the new one in its place
            const std::wstring old = p.install_exe + L".old";
            if (!MoveFileExW(p.install_exe.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING) ||
                !MoveFileExW(fresh.c_str(), p.install_exe.c_str(), 0)) {
                const DWORD e = GetLastError();
                DeleteFileW(fresh.c_str());
                if (why) *why = "replace: " + win_error(e);
                return false;
            }
        }
    }
    std::string w;
    const bool ok = make_link(p.desktop_lnk, p.install_exe, L"", &w) & make_link(p.menu_lnk, p.install_exe, L"", &w);
    if (!ok && why) *why = w;
    refresh_shell_icons();
    return ok;
}

bool pc_set_startup(bool on, std::string* why) {
    const PcPaths p = pc_paths();
    if (!on) return delete_if_there(p.startup_lnk, why);
    if (!pc_installed() && !pc_install(why)) return false;   // Windows starts the installed copy, never a download's
    return make_link(p.startup_lnk, p.install_exe, L"--tray", why);
}

// The running exe cannot delete itself: a helper waits for this process to end (an event: Wait-Process), then deletes the path
// (a file, or a folder with what it holds)
bool pc_delete_after_exit(const std::wstring& path, unsigned long* helper_pid, std::string* why) {
    std::wstring target = path;
    for (size_t k = 0; (k = target.find(L'\'', k)) != std::wstring::npos; k += 2) target.insert(k, 1, L'\'');
    wchar_t sys[MAX_PATH];
    GetSystemDirectoryW(sys, MAX_PATH);
    const std::wstring ps = std::wstring(sys) + L"\\WindowsPowerShell\\v1.0\\powershell.exe";
    std::wstring cmd = L"\"" + ps + L"\" -NoProfile -NonInteractive -WindowStyle Hidden -Command \"Wait-Process -Id " +
                       std::to_wstring(GetCurrentProcessId()) + L" -ErrorAction SilentlyContinue; Remove-Item -LiteralPath '" + target +
                       L"' -Recurse -Force\"";
    STARTUPINFOW si{};   // a hidden console of its own (PowerShell does nothing when DETACHED_PROCESS); it outlives this one
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(ps.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, sys, &si, &pi)) {
        if (why) *why = win_error(GetLastError());
        return false;
    }
    if (helper_pid) *helper_pid = pi.dwProcessId;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

PcRemove pc_remove() {
    PcRemove r;
    const PcPaths p = pc_paths();
    delete_if_there(p.desktop_lnk, &r.why);
    delete_if_there(p.menu_lnk, &r.why);
    delete_if_there(p.startup_lnk, &r.why);
    if (pc_running_installed()) {
        // the running exe cannot delete itself: the folder goes once this process has ended
        std::string w;
        if (!pc_delete_after_exit(p.install_dir, &r.helper_pid, &w)) {
            if (r.why.empty()) r.why = "the copy's delete helper: " + w;
            return r;
        }
        r.deferred = true;
    } else if (exists(p.install_dir)) {
        delete_if_there(p.install_exe, &r.why);
        DeleteFileW((p.install_exe + L".old").c_str());
        DeleteFileW((p.install_exe + L".new").c_str());
        if (!RemoveDirectoryW(p.install_dir.c_str()) && r.why.empty()) r.why = to_utf8(p.install_dir) + ": " + win_error(GetLastError());
    }
    r.ok = r.why.empty();
    return r;
}

std::string exe_version(const std::wstring& exe) {
    std::string out;
    if (!run_capture(exe, L"--version", 10000, &out)) return "";
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ')) out.pop_back();
    const size_t nl = out.find_last_of('\n');
    return nl == std::string::npos ? out : out.substr(nl + 1);
}

std::string pc_handoff(const std::wstring& args, bool start_test, std::string* answer) {
    if (!pc_installed() || pc_running_installed()) return "none";
    const PcPaths p = pc_paths();
    const std::string inst = exe_version(p.install_exe);
    bool replaced = false;
    if (inst.empty() || sf6up::newer(kSorterVersion, inst)) {
        std::string why;
        if (!pc_install(&why)) return "failed: " + why;
        replaced = true;
    }
    if (start_test) {
        if (!run_capture(p.install_exe, L"--version", 10000, answer)) return "failed: the installed copy does not start";
    } else {
        STARTUPINFOW si{};
        si.cb = sizeof si;
        PROCESS_INFORMATION pi{};
        std::wstring cmd = L"\"" + p.install_exe + L"\"" + (args.empty() ? L"" : L" " + args);
        if (!CreateProcessW(p.install_exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, p.install_dir.c_str(), &si, &pi))
            return "failed: " + win_error(GetLastError());
        AllowSetForegroundWindow(pi.dwProcessId);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    return replaced ? "replaced" : "started";
}

bool pc_instance_claim() {
    if (g_mutex) return true;
    const std::wstring name = L"Local\\SF6_OVERDRIVE_Manager" + instance_suffix();
    HANDLE m = CreateMutexW(nullptr, TRUE, name.c_str());
    if (!m) return true;   // no mutex at all: run (never blocked by it)
    if (GetLastError() == ERROR_ALREADY_EXISTS) { CloseHandle(m); return false; }
    g_mutex = m;
    return true;
}

void pc_instance_release() {
    if (g_mutex) { ReleaseMutex(g_mutex); CloseHandle(g_mutex); g_mutex = nullptr; }
}

const wchar_t* pc_window_class() {
    static const std::wstring c = L"SF6_OVERDRIVE_Manager" + instance_suffix();
    return c.c_str();
}

bool pc_instance_forward(const std::wstring& payload) {
    HWND h = FindWindowW(pc_window_class(), nullptr);
    if (!h) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid) AllowSetForegroundWindow(pid);
    COPYDATASTRUCT cd{};
    cd.dwData = kPcForward;
    cd.cbData = DWORD((payload.size() + 1) * sizeof(wchar_t));
    cd.lpData = (void*)payload.c_str();
    DWORD_PTR res = 0;
    return SendMessageTimeoutW(h, WM_COPYDATA, 0, (LPARAM)&cd, SMTO_ABORTIFHUNG, 5000, &res) != 0;
}
