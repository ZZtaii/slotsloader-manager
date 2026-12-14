// SF6 Mod Suite updater: the steps, without the game. What the in-game host runs off the game thread, and what the end-to-end driver
// (updater/tests) runs on a fake game folder, the same code: the check (installed packages against the manifest) and the install
// (download, sizes and sha256, extraction into a staging tree, Smart App Control, the swap).
//
// Files (reframework/data/SF6_Update_data/ of the game folder):
//   state.json         the module's state and its one setting (update_logic.hpp, State)
//   swap_journal.json  only during a swap (update_fs.hpp)
//   staging/           only during an install: zips/ (the downloads), tree/ (their files)
//   downloads/         the zips of the installs, kept for the players who install with Fluffy Mod Manager (it keeps its own copy
//                      of each zip): the last one of each package; previous_version/ the one before it (two versions at most)
//   update.log         what it did, the last lines
#pragma once

#include <atomic>
#include <functional>
#include <string>
#include <vector>

#include "update_fs.hpp"
#include "update_logic.hpp"
#include "update_net.hpp"
#include "update_sign.hpp"

namespace sf6up {

constexpr const char* kDataDir = "reframework/data/SF6_Update_data";

struct Paths {
    std::wstring root, data, state, journal, staging, log, downloads, previous;
    explicit Paths(const std::wstring& game_root);
};

using LogFn = std::function<void(const std::string&)>;
// One dated line at the end of update.log (any thread; the file starts again once it is over 256 KiB, at a process's first line).
// The game's host and the mod sorter both write there.
void append_log(const Paths& p, const std::string& line);

// The state file, read and written under one lock (the check, the answers and the clean-up may run on different threads)
State load_state(const Paths& p);
bool update_state(const Paths& p, const std::function<void(State&)>& change);

// At start, before anything: a swap that stopped in the middle undone
void recover(const Paths& p, const LogFn& log);
// Once the new version has run: the old copies of the last update deleted
void cleanup(const Paths& p, const LogFn& log);

// ---- the check ----
struct CheckResult {
    bool ok = false;              // the manifest was read
    std::string why;
    Plan plan;                    // plan.items empty: nothing to offer
};
// manifest: the manifest as fetched, its signature checked (fetch_manifest in game; verify_manifest on a file in the tests). One whose
// signature was not checked is refused before anything of it is read. Then (updater 11) a manifest of a lower suite than state.json's
// highest_verified_suite (an older signed manifest replayed) is refused, and a higher one raises it (only where a package of the
// suite is installed: nothing is written elsewhere). The plan of an accepted manifest carries verified. The player's answers about
// new packages (state.json declined_new / seen_installed) are read here; the packages installed and not yet in seen_installed are
// added to it.
CheckResult run_check(const Paths& p, const VersionReader& version_of, const SignedManifest& manifest, const std::string& ignored);

// ---- the install ----
enum class Fail { None, Download, Check, Package, Blocked, Files };
struct InstallResult {
    bool ok = false;
    Fail fail = Fail::None;
    std::string why;              // for the log
    std::string what;             // for the player: the file Smart App Control blocks
    SwapResult swap;
};
// Where an install is, for whoever shows it (the game's ticker, the sorter's window): written by the thread that installs, read
// from any other. The download is counted in bytes over the plan's zips (their sizes are the manifest's).
struct Progress {
    enum Step : int { Idle, Download, Install };   // Install: the zips are there (checks, Smart App Control, the swap)
    std::atomic<int> step{Idle};
    std::atomic<int64_t> done{0}, total{0};
    int percent() const;                           // of the download, 0 to 100
    void reset() { step.store(Idle); done.store(0); total.store(0); }
};
// Fetch one package's zip to `dest` (in game: https from the release; the tests: a local copy), telling `bytes` what it has
// received so far. Its size and sha256 are checked after.
using Fetch = std::function<bool(const PlanItem&, const std::wstring& dest, const BytesFn& bytes, std::string* why)>;
// How a planned zip's files go into the staging tree, from the zip's bytes (read once, size and sha256 checked on these very bytes
// just before). Empty (the game, the tests): extract_zip_data, every entry checked. The Manager (tools/sorter) gives its own for a
// zip that is no package (REFramework's: two files of its root), extract_zip_data for the rest.
using Unpack = std::function<bool(const PlanItem&, const std::string& zip_data, const std::wstring& tree, Staged* out, std::string* why)>;
// A plan without `verified` (not made from a signed manifest) is refused: nothing is fetched. Each zip is fetched, its size and
// sha256 checked (a mismatch stops everything, nothing changed); then each one is read once into memory, those bytes checked again and
// unpacked (a zip changed on disk since its first check is refused, never unpacked).
InstallResult run_install(const Paths& p, const Plan& plan, const Fetch& fetch, const LogFn& log, int fail_at = -1,
                          Progress* progress = nullptr, const Unpack& unpack = nullptr);
// After an install: its zips (in `from`) moved into downloads/; a zip of the same package already there (asset_family) goes to
// downloads/previous_version/, in place of the one there. Never fails the install: what could not be kept is logged.
// Returns the zips kept.
int keep_downloads(const Paths& p, const std::vector<std::string>& assets, const std::wstring& from, const LogFn& log);
// The newest zip of downloads/ ("" when there is none)
std::wstring newest_download(const Paths& p);
// Explorer on downloads/, the newest zip selected (the folder alone when there is none). False when Explorer could not start.
bool show_downloads(const Paths& p);

// The fetch the game uses: the asset of the manifest's release on GitHub
bool fetch_from_github(const std::string& tag, const PlanItem& item, const std::wstring& dest, const BytesFn& bytes, std::string* why);
// The manifest of the latest release and its signature, manifest.json.sig of the same release (the tag the latest address redirects
// to), checked (update_sign.hpp) before anything of it is read: false (why says it) when either cannot be fetched or the signature
// is not a valid one of its exact bytes by one of `keys` = no manifest.
bool fetch_manifest(SignedManifest* out, std::string* why, const KeySet& keys = trusted_keys());
// The same for one release, by its tag ("v1.69.0": the Manager's look at a release the server announced)
bool fetch_manifest_at(const std::string& tag, SignedManifest* out, std::string* why, const KeySet& keys = trusted_keys());

}  // namespace sf6up
