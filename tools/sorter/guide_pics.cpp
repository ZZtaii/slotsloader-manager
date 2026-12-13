// SF6 OVERDRIVE MANAGER -- the Help section's pictures: downloaded on demand, checked, cached (guide_pics.hpp).
#include "guide_pics.hpp"

#include <windows.h>

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <thread>

#include "../../updater/src/update_fs.hpp"
#include "../../updater/src/update_logic.hpp"
#include "../../updater/src/update_net.hpp"

namespace guide {
namespace {

struct Entry {
    int attempts = 0;
    bool loading = false, failed = false;
    ULONGLONG failed_at = 0;
};
struct Shared {
    std::mutex m;
    std::map<std::string, Entry> e;
    std::wstring dir;
    std::function<bool()> allowed;
    int active = 0;
    ULONGLONG gate_at = 0;
    bool gate_ok = true;
};
std::shared_ptr<Shared>& shared() {
    static std::shared_ptr<Shared> s = std::make_shared<Shared>();
    return s;
}

std::wstring wide(const std::string& s) { return std::wstring(s.begin(), s.end()); }   // hex names and picture ids: ASCII

std::wstring cache_path(const std::wstring& dir, const PictureInfo& i) { return dir + L"\\" + wide(i.sha256) + L".jpg"; }

// the cache file, hashed again; one that does not match is deleted
bool cache_read(const std::wstring& dir, const PictureInfo& i, std::string* out) {
    if (dir.empty()) return false;
    const std::wstring p = cache_path(dir, i);
    if (GetFileAttributesW(p.c_str()) == INVALID_FILE_ATTRIBUTES) return false;
    std::string data;
    if (!sf6up::read_file(p, &data, (size_t)i.size + 1) || !picture_verify(data, i)) { DeleteFileW(p.c_str()); return false; }
    *out = std::move(data);
    return true;
}

bool cache_write(const std::wstring& dir, const PictureInfo& i, const std::string& data) {
    if (dir.empty()) return false;
    CreateDirectoryW(dir.c_str(), nullptr);
    return sf6up::write_file(cache_path(dir, i), data);
}

void prune(const std::wstring& dir) {
    if (dir.empty()) return;
    std::set<std::wstring> keep;
    for (const std::string& h : picture_hashes()) keep.insert(wide(h) + L".jpg");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (!keep.count(fd.cFileName)) DeleteFileW((dir + L"\\" + fd.cFileName).c_str());
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

void download(std::shared_ptr<Shared> sh, std::string id, PictureInfo info) {
    std::string body;
    const sf6up::HttpResult h = sf6up::http_get(std::string(kPictureBase) + "/img/" + id + ".jpg", (size_t)info.size, &body);   // more than the expected size = failure
    bool ok = h.ok && picture_verify(body, info);
    if (ok) ok = cache_write(sh->dir, info, body);
    std::lock_guard<std::mutex> g(sh->m);
    Entry& e = sh->e[id];
    e.loading = false;
    e.failed = !ok;
    e.failed_at = GetTickCount64();
    --sh->active;
}

}  // namespace

bool picture_verify(const std::string& data, const PictureInfo& info) {
    std::string why;
    return info.size > 0 && info.sha256.size() == 64 && sf6up::verify_bytes(data, info.size, info.sha256, &why);
}

bool online_disabled(const std::wstring& game_dir) {
    if (game_dir.empty()) return false;
    std::string t;
    if (!sf6up::read_file(game_dir + L"\\reframework\\data\\sf6core\\online.json", &t, 4096)) return false;
    size_t p = t.find("\"disable_online\"");
    if (p == std::string::npos) return false;
    p = t.find(':', p);
    if (p == std::string::npos) return false;
    p = t.find_first_not_of(" \t\r\n", p + 1);
    return p != std::string::npos && t.compare(p, 4, "true") == 0;
}

void pics_init(const std::wstring& cache_dir, std::function<bool()> online_allowed) {
    auto sh = shared();
    std::lock_guard<std::mutex> g(sh->m);
    sf6up::allow_extra_host(std::string(kPictureBase).substr(8));   // the guide's host, for this program only (set once, before any thread)
    sh->dir = cache_dir;
    sh->allowed = std::move(online_allowed);
    prune(cache_dir);
}

PicState picture_get(const std::string& id, std::string* jpeg) {
    PictureInfo info;
    if (!picture_info(id, info)) return PicState::Failed;
    auto sh = shared();
    std::unique_lock<std::mutex> g(sh->m);
    if (cache_read(sh->dir, info, jpeg)) return PicState::Ready;
    Entry& e = sh->e[id];
    if (e.loading) return PicState::Loading;
    const ULONGLONG now = GetTickCount64();
    if (e.failed && (e.attempts >= 2 || now - e.failed_at < 5000)) return PicState::Failed;   // once more at most, not at once
    if (now - sh->gate_at > 1000 || sh->gate_at == 0) { sh->gate_ok = !sh->allowed || sh->allowed(); sh->gate_at = now ? now : 1; }
    if (!sh->gate_ok) return PicState::Refused;
    if (sh->active >= 2) return PicState::Loading;   // two at a time: this one waits for its turn
    ++e.attempts;
    e.loading = true;
    e.failed = false;
    ++sh->active;
    std::thread(download, sh, id, info).detach();
    return PicState::Loading;
}

// ------------------------------------------------------------------------------------------------------------------------------ the test

int pics_selftest(const std::function<void(const std::string&)>& say) {
    int bad = 0;
    auto check = [&](bool ok, const char* what) { say(std::string(ok ? "ok    " : "FAIL  ") + what); if (!ok) ++bad; };
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring root = std::wstring(tmp) + L"sf6_guide_selftest_" + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(root.c_str(), nullptr);
    const std::wstring dir = root + L"\\pics";

    PictureInfo good;
    const std::string data = std::string("\xFF\xD8 a good picture's bytes ") + std::string(300, 'x');
    good.size = (int64_t)data.size();
    good.sha256 = sf6up::sha256_bytes(data);
    check(picture_verify(data, good), "a good file is kept");
    std::string tampered = data;
    tampered[40] ^= 1;
    check(!picture_verify(tampered, good), "a file with one byte changed is refused");
    check(!picture_verify(data + "x", good), "a file longer than expected is refused");
    check(!picture_verify(data.substr(0, data.size() - 1), good), "a file shorter than expected is refused");
    check(!picture_verify(std::string(), good), "an empty file is refused");
    PictureInfo none = good;
    none.sha256 = "zz";
    check(!picture_verify(data, none), "an unknown hash is refused");

    check(cache_write(dir, good, data), "a verified file goes into the cache");
    std::string back;
    check(cache_read(dir, good, &back) && back == data, "the cache gives it back after hashing it again");
    check(sf6up::write_file(cache_path(dir, good), tampered), "(the cached file is tampered with)");
    check(!cache_read(dir, good, &back) && GetFileAttributesW(cache_path(dir, good).c_str()) == INVALID_FILE_ATTRIBUTES,
          "a tampered cache file is refused and deleted");

    sf6up::write_file(dir + L"\\not_in_the_list.jpg", "old");
    const std::vector<std::string> hashes = picture_hashes();
    const bool have = !hashes.empty();
    PictureInfo real;
    if (have) { real.sha256 = hashes[0]; real.size = 1; }
    if (have) sf6up::write_file(cache_path(dir, real), "kept");
    prune(dir);
    check(GetFileAttributesW((dir + L"\\not_in_the_list.jpg").c_str()) == INVALID_FILE_ATTRIBUTES, "the cleanup deletes a file that is not in the pack's list");
    check(have && GetFileAttributesW(cache_path(dir, real).c_str()) != INVALID_FILE_ATTRIBUTES, "the cleanup keeps a file that is in it");

    const std::wstring game = root + L"\\game";
    const std::wstring od = game + L"\\reframework\\data\\sf6core";
    CreateDirectoryW(game.c_str(), nullptr);
    CreateDirectoryW((game + L"\\reframework").c_str(), nullptr);
    CreateDirectoryW((game + L"\\reframework\\data").c_str(), nullptr);
    CreateDirectoryW(od.c_str(), nullptr);
    check(!online_disabled(game), "no online.json: online is allowed");
    sf6up::write_file(od + L"\\online.json", "{\n    \"disable_online\": true\n}\n");
    check(online_disabled(game), "online.json true: Disable Online is on");
    sf6up::write_file(od + L"\\online.json", "{\n    \"disable_online\": false\n}\n");
    check(!online_disabled(game), "online.json false: online is allowed");

    const std::vector<std::string> ids = picture_ids();
    bool listed = !ids.empty();
    for (const std::string& id : ids) {
        PictureInfo i;
        listed = listed && picture_info(id, i) && i.sha256.size() == 64 && i.size > 0 && i.w > 0 && i.h > 0;
    }
    check(listed, "every picture of the pack has a sha256, a size and its dimensions");

    // Disable Online on: nothing is sent, the state says so (an empty cache folder, no thread started)
    pics_init(root + L"\\empty_cache", [] { return false; });
    std::string none_bytes;
    check(!ids.empty() && picture_get(ids[0], &none_bytes) == PicState::Refused, "with Disable Online on a picture is refused, not downloaded");

    // clean up the test's folders
    for (const std::wstring& f : {dir + L"\\" + wide(good.sha256) + L".jpg", cache_path(dir, real), od + L"\\online.json"}) DeleteFileW(f.c_str());
    for (const std::wstring& d : {od, game + L"\\reframework\\data", game + L"\\reframework", game, dir, root + L"\\empty_cache", root}) RemoveDirectoryW(d.c_str());
    say(bad ? "FAILED" : "all passed");
    return bad;
}

}  // namespace guide
